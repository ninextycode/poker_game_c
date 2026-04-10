#include "hand_data/hand.h"
#include "round_view/canonical_form_cards.h"

#include <CLI/CLI.hpp>

#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <numeric>
#include <omp.h>
#include <optional>
#include <stdexcept>
#include <vector>

using namespace std;

namespace {

void flagBurnedCards(vector<bool>& dead, const vector<uint8_t>& burned) {
    for (uint8_t c : burned) {
        if (c >= 52) {
            throw runtime_error("invalid card in burned vector");
        }
        if (dead[c]) {
            throw runtime_error("card used twice in burned vector");
        }
        dead[c] = true;
    }
}

void generateCombinations(
    vector<vector<uint8_t>>& combinations,
    size_t n_cards_needed,
    const vector<bool>& burned_cards_mask,
    const vector<uint8_t>& card_deck,
    size_t start_idx,
    vector<uint8_t> current_combination
) {
    if (n_cards_needed == 0) {
        combinations.push_back(current_combination);
        return;
    }
    if (n_cards_needed > card_deck.size() - start_idx) {
        return;
    }
    for (size_t i = start_idx; i < card_deck.size() - (n_cards_needed - 1); i++) {
        uint8_t card = card_deck[i];
        if (burned_cards_mask[card]) {
            continue;
        }
        current_combination.push_back(card);
        generateCombinations(
            combinations,
            n_cards_needed - 1,
            burned_cards_mask,
            card_deck,
            i + 1,
            current_combination
        );
        current_combination.pop_back();
    }
}

/**
 * 8-byte magic, uint8_t n_players, uint8_t n_community, uint64_t LE row count,
 * rows × (2 * n_players + n_community) card ordinals (0..51), player hands in order then board.
 */
constexpr array<char, 8> k_export_magic{{'2', 'P', 'F', 'C', 'A', 'N', 'v', '3'}};

void write_u64_le(ostream& o, uint64_t v) {
    for (int i = 0; i < 8; ++i) {
        o.put(static_cast<char>((v >> (8 * i)) & 0xff));
    }
}

void appendHuRecord(vector<uint8_t>& chunk, const Hand& h1, const Hand& h2, const vector<uint8_t>& board) {
    chunk.push_back(h1[0]);
    chunk.push_back(h1[1]);
    chunk.push_back(h2[0]);
    chunk.push_back(h2[1]);
    chunk.insert(chunk.end(), board.begin(), board.end());
}

}  // namespace

int main(int argc, char** argv) {
    CLI::App app{
        "Enumerate canonical heads-up situations (two hole-card hands + n_community board cards); 2PFCANv3 format "
        "(only n_players=2 supported for now)"
    };
    string output_file;
    int n_players = 2;
    int n_community = 3;
    optional<int> num_threads;
    app.add_option(
        "-o,--output",
        output_file,
        "Path of the binary blob to write (parent dirs are created)");
    app.add_option(
        "-j,--jobs",
        num_threads,
        "Number of OpenMP threads (default: implementation / OMP_NUM_THREADS)")
        ->check(CLI::PositiveNumber);
    app.add_option(
        "--n_players",
        n_players,
        "Must be 2 (two players; more may be added later)")
        ->check(CLI::PositiveNumber);
    app.add_option(
        "--n_community",
        n_community,
        "Number of community / board cards (e.g. 3 flop, 4 turn)")
        ->check(CLI::NonNegativeNumber);
    CLI11_PARSE(app, argc, argv);

    if (n_players != 2) {
        throw runtime_error("count_player_states: only --n_players 2 is supported for now");
    }
    if (n_community < 0 || n_community > 5) {
        cerr << "--n_community must be in [0, 5]\n";
        return 1;
    }
    const int cards_needed = 2 * n_players + n_community;
    if (cards_needed > 52) {
        cerr << "2 * n_players + n_community must be <= 52\n";
        return 1;
    }

    const size_t record_bytes = static_cast<size_t>(2 * n_players + n_community);

    const filesystem::path bin_path =
        output_file.empty() ? filesystem::path{} : filesystem::path{output_file};

    unique_ptr<ofstream> export_file;
    streamoff export_count_pos = 0;

    if (!bin_path.empty()) {
        if (n_players > 255 || n_community > 255) {
            throw runtime_error("n_players and n_community must fit in one byte each");
        }
        const filesystem::path parent = bin_path.parent_path();
        if (!parent.empty()) {
            filesystem::create_directories(parent);
        }
        export_file = make_unique<ofstream>(bin_path, ios::binary);
        if (!export_file->good()) {
            throw runtime_error("cannot open for write: " + bin_path.string());
        }
        export_file->write(k_export_magic.data(), static_cast<streamsize>(k_export_magic.size()));
        export_file->put(static_cast<char>(static_cast<unsigned char>(n_players)));
        export_file->put(static_cast<char>(static_cast<unsigned char>(n_community)));
        export_count_pos = export_file->tellp();
        write_u64_le(*export_file, 0);
    }

    vector<uint8_t> full_deck(52);
    iota(full_deck.begin(), full_deck.end(), 0);

    const vector<bool> no_dead(52, false);
    vector<vector<uint8_t>> all_hands_p1;
    vector<uint8_t> empty_cur;
    generateCombinations(all_hands_p1, 2, no_dead, full_deck, 0, empty_cur);

    uint64_t count_canonical = 0;
    atomic<uint64_t> hand1_slice_log_seq{0};

    if (num_threads.has_value()) {
        omp_set_num_threads(*num_threads);
    }

    #pragma omp parallel for schedule(dynamic) reduction(+ : count_canonical)
    for (size_t h1_i = 0; h1_i < all_hands_p1.size(); ++h1_i) {
        const uint64_t log_n = hand1_slice_log_seq.fetch_add(1, memory_order_relaxed) + 1;

        #pragma omp critical(count_player_states_log)
        {
            cerr << "[count_player_states] progress " << log_n << '/' << all_hands_p1.size()
                 << " hand1-slices (n_community=" << n_community << ")\n";
        }

        const vector<uint8_t>& h1_cards = all_hands_p1[h1_i];
        const Hand h1{h1_cards[0], h1_cards[1]};

        vector<uint8_t> export_chunk;
        if (export_file) {
            export_chunk.reserve(record_bytes * 1024);
        }

        vector<bool> dead_after_h1(52, false);
        flagBurnedCards(dead_after_h1, h1_cards);

        vector<vector<uint8_t>> hands2;
        vector<uint8_t> cur2;
        generateCombinations(hands2, 2, dead_after_h1, full_deck, 0, cur2);

        for (const vector<uint8_t>& h2_cards : hands2) {
            const Hand h2{h2_cards[0], h2_cards[1]};

            if (!CanonicalFormCards::isCanonicalHandsAndBoard(
                    {h1, h2},
                    {},
                    CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT
                )) {
                continue;
            }

            vector<bool> dead_after_h2 = dead_after_h1;
            flagBurnedCards(dead_after_h2, h2_cards);

            vector<vector<uint8_t>> boards;
            vector<uint8_t> cur_board;
            generateCombinations(
                boards,
                static_cast<size_t>(n_community),
                dead_after_h2,
                full_deck,
                0,
                cur_board);

            for (const vector<uint8_t>& board : boards) {
                if (!CanonicalFormCards::isCanonicalHandsAndBoard(
                        {h1, h2},
                        board,
                        CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT
                    )) {
                    continue;
                }
                ++count_canonical;
                if (export_file) {
                    appendHuRecord(export_chunk, h1, h2, board);
                }
            }
        }

        if (export_file && !export_chunk.empty()) {
            #pragma omp critical(count_player_states_export)
            {
                export_file->write(
                    reinterpret_cast<const char*>(export_chunk.data()),
                    static_cast<streamsize>(export_chunk.size()));
            }
        }
    }

    if (export_file && export_file->good()) {
        export_file->seekp(export_count_pos);
        write_u64_le(*export_file, count_canonical);
        export_file->close();
    }

    cout << count_canonical << '\n';
    return 0;
}
