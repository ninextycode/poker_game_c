#include "hand_data/card.h"
#include "hand_data/hand.h"
#include "round_view/canonical_form_cards.h"
#include "solver/round_cards/generate_combinations.h"
#include "solver/serialization/binary_utils.h"

#include <CLI/CLI.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <numeric>
#include <omp.h>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace std;

namespace {

string holeLabel(const Hand& h) {
    const uint8_t lo = min(h[0], h[1]);
    const uint8_t hi = max(h[0], h[1]);
    return Card::cardIndexToString(lo) + Card::cardIndexToString(hi);
}

/**
 * 8-byte magic, uint8_t k board cards, uint64_t row count n,
 * n rows × k card ordinals (board only). Hands live in filename boards_<h1>_<h2>.bin
 */
constexpr array<char, 8> k_boards_magic{{'2', 'P', 'B', 'R', 'D', 'V', '0', '1'}};

bool validateOutputDir(const filesystem::path& out_dir, bool force) {
    error_code ec;
    if (filesystem::exists(out_dir, ec)) {
        if (ec) {
            cerr << "count_player_states_per_preflop: cannot stat output path: " << out_dir.string() << " ("
                 << ec.message() << ")\n";
            return false;
        }
        if (!filesystem::is_directory(out_dir)) {
            cerr << "count_player_states_per_preflop: output path exists and is not a directory: "
                 << out_dir.string() << '\n';
            return false;
        }
        const bool empty = filesystem::is_empty(out_dir, ec);
        if (ec) {
            cerr << "count_player_states_per_preflop: cannot read output directory: " << ec.message() << '\n';
            return false;
        }
        if (!empty && !force) {
            cerr << "count_player_states_per_preflop: output directory is not empty; use -f to proceed\n";
            return false;
        }
        return true;
    }
    if (ec) {
        cerr << "count_player_states_per_preflop: cannot stat output path: " << ec.message() << '\n';
        return false;
    }
    filesystem::create_directories(out_dir, ec);
    if (ec) {
        cerr << "count_player_states_per_preflop: cannot create directory " << out_dir.string() << ": "
             << ec.message() << '\n';
        return false;
    }
    return true;
}

void writeBoardsForPair(
    const filesystem::path& out_dir,
    const Hand& h1,
    const Hand& h2,
    int n_community,
    const vector<uint8_t>& full_deck,
    uint64_t& out_row_count
) {
    const string fname = "boards_" + holeLabel(h1) + '_' + holeLabel(h2) + ".bin";
    const filesystem::path path = out_dir / fname;

    ofstream out(path, ios::binary);
    if (!out.good()) {
        throw runtime_error("cannot open for write: " + path.string());
    }

    out.write(k_boards_magic.data(), static_cast<streamsize>(k_boards_magic.size()));
    out.put(static_cast<char>(static_cast<unsigned char>(n_community)));
    const streamoff count_pos = out.tellp();
    BinaryUtils::write<uint64_t>(out, 0);

    vector<bool> dead(52, false);
    flagBurnedCards(dead, vector<uint8_t>{h1[0], h1[1]});
    flagBurnedCards(dead, vector<uint8_t>{h2[0], h2[1]});

    vector<vector<uint8_t>> boards;
    vector<uint8_t> cur_board;
    generateCombinations(
        boards,
        static_cast<size_t>(n_community),
        dead,
        full_deck,
        0,
        std::move(cur_board));

    uint64_t n = 0;
    for (const vector<uint8_t>& board : boards) {
        const Hand hu_hands[2] = {h1, h2};
        if (CanonicalFormCards::isCanonicalHandsAndBoard(
                span<const Hand>(hu_hands),
                span<const uint8_t>(board),
                CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT
            )) {
            out.write(reinterpret_cast<const char*>(board.data()), static_cast<streamsize>(board.size()));
            ++n;
        }
    }

    out.seekp(count_pos);
    BinaryUtils::write<uint64_t>(out, n);
    out.close();
    if (!out.good()) {
        throw runtime_error("write failed: " + path.string());
    }
    out_row_count += n;
}

}  // namespace

int main(int argc, char** argv) {
    CLI::App app{
        "Enumerate canonical HU boards per preflop pair; one file boards_<h1>_<h2>.bin per canonical hole "
        "matchup (2PBRDV01 board-only rows)"
    };
    string output_dir;
    int n_players = 2;
    int n_community = 3;
    bool force = false;
    optional<int> num_threads;
    app.add_option("-o,--output", output_dir, "Directory for per-pair board blobs")->required();
    app.add_flag("-f,--force", force, "Allow a non-empty output directory");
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
        throw runtime_error("count_player_states_per_preflop: only --n_players 2 is supported for now");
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

    const filesystem::path out_path{output_dir};
    if (!validateOutputDir(out_path, force)) {
        return 1;
    }

    vector<uint8_t> full_deck(52);
    iota(full_deck.begin(), full_deck.end(), 0);

    const vector<bool> no_dead(52, false);
    vector<vector<uint8_t>> all_hands_p1;
    vector<uint8_t> empty_cur;
    generateCombinations(all_hands_p1, 2, no_dead, full_deck, 0, empty_cur);

    atomic<uint64_t> total_rows{0};
    atomic<uint64_t> hand1_slice_log_seq{0};

    if (num_threads.has_value()) {
        omp_set_num_threads(*num_threads);
    }

    #pragma omp parallel for schedule(dynamic)
    for (size_t h1_i = 0; h1_i < all_hands_p1.size(); ++h1_i) {
        const uint64_t log_n = hand1_slice_log_seq.fetch_add(1, memory_order_relaxed) + 1;

        #pragma omp critical(count_player_states_per_preflop_log)
        {
            cerr << "[count_player_states_per_preflop] progress " << log_n << '/' << all_hands_p1.size()
                 << " hand1-slices (n_community=" << n_community << ")\n";
        }

        const vector<uint8_t>& h1_cards = all_hands_p1[h1_i];
        const Hand h1{h1_cards[0], h1_cards[1]};

        vector<bool> dead_after_h1(52, false);
        flagBurnedCards(dead_after_h1, h1_cards);

        vector<vector<uint8_t>> hands2;
        vector<uint8_t> cur2;
        generateCombinations(hands2, 2, dead_after_h1, full_deck, 0, cur2);

        for (const vector<uint8_t>& h2_cards : hands2) {
            const Hand h2{h2_cards[0], h2_cards[1]};

            const Hand hu_hands[2] = {h1, h2};
            if (!CanonicalFormCards::isCanonicalHandsAndBoard(
                    span<const Hand>(hu_hands),
                    span<const uint8_t>{},
                    CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT
                )) {
                continue;
            }

            uint64_t pair_rows = 0;
            writeBoardsForPair(out_path, h1, h2, n_community, full_deck, pair_rows);
            total_rows.fetch_add(pair_rows, memory_order_relaxed);
        }
    }

    cout << total_rows.load(memory_order_relaxed) << '\n';
    return 0;
}
