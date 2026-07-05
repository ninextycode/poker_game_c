// Generate gtl flat_hash_map files mapping (stage, intermediate id) to canonical form ids.
//
// Usage:
//   canonical_generate_canonical_map_solver_exec -n 1000000 -o data/canonical_backup
//
// All four map types are generated unless one or more type flags are given.
//
// Flags:
//   -n, --samples N      Random deals to sample (0 = full enumeration)
//   -o, --output-dir DIR Output directory (default: current directory)
//   --no-output          Time canonical calls only; do not write map files
//   --shsd               Single-hand stage-dependent map
//   --shsi               Single-hand stage-independent map
//   --mhsd               Multihand stage-dependent map
//   --mhsi               Multihand stage-independent map

#include "solver/exec/canonical_map_file.h"

#include "gtl/phmap_dump.hpp"
#include "hand_data/stage.h"
#include "solver/misc_utils/rng.h"
#include "solver/round_cards/card_sampler.h"
#include "solver/round_cards/generate_combinations.h"

#include <CLI/CLI.hpp>

#include <chrono>
#include <filesystem>
#include <iostream>
#include <numeric>
#include <random>
#include <sstream>
#include <string>
#include <vector>

using namespace std;
using namespace canonical_map;

namespace {

struct BuildStats {
    uint64_t n_deals = 0;
    uint64_t n_entries = 0;
    // Wall time spent strictly inside canonicalValueForDeal, summed over all calls.
    double canonical_seconds = 0.0;
};

void writeMap(
    const filesystem::path& path,
    MapKind kind,
    uint8_t n_players,
    const CanonMap& map
) {
    const filesystem::path parent = path.parent_path();
    if (!parent.empty()) {
        filesystem::create_directories(parent);
    }

    detail::MapFileHeader file_header{};
    file_header.magic = detail::k_map_magic;
    file_header.kind = static_cast<uint8_t>(kind);
    file_header.n_players = n_players;

    gtl::BinaryOutputArchive ar(path.string().c_str());
    ar.saveBinary(file_header);
    if (!ar.saveBinary(map)) {
        throw runtime_error("canonical_map: phmap_dump failed: " + path.string());
    }
}

vector<int> pokerCommunitySizes(size_t n_players) {
    vector<int> sizes;
    for (int nb : {0, 3, 4, 5}) {
        if (2 * static_cast<int>(n_players) + nb <= 52) {
            sizes.push_back(nb);
        }
    }
    return sizes;
}

void insertEntry(CanonMap& map, MapKey key, uint64_t value, MapKind kind) {
    auto [it, inserted] = map.try_emplace(key, value);
    if (!inserted && it->second != value) {
        ostringstream oss;
        oss << "canonical_map: conflicting mapping for " << kindLabel(kind)
            << " stage=" << int(key.stage) << " n_cards=" << int(key.n_cards)
            << " existing=" << it->second << " new=" << value;
        throw runtime_error(oss.str());
    }
}

void recordDeal(
    CanonMap& map,
    MapKind kind,
    const vector<Hand>& hands,
    const vector<uint8_t>& board,
    BuildStats& stats
) {
    const MapKey key = makeMapKey(hands, board);

    const auto t0 = chrono::steady_clock::now();
    const uint64_t value = canonicalValueForDeal(kind, hands, board);
    const auto t1 = chrono::steady_clock::now();
    stats.canonical_seconds += chrono::duration<double>(t1 - t0).count();
    ++stats.n_deals;

    insertEntry(map, key, value, kind);
}

BuildStats buildMapSampled(
    CanonMap& map,
    MapKind kind,
    uint64_t n_samples
) {
    const int sampler_players = isSingleHandKind(kind) ? 1 : static_cast<int>(k_multihand_players);
    CardSampler sampler(sampler_players, random_device{}());
    rng::SplitMix64 stage_rng(random_device{}());

    static constexpr Stage k_stages[] = {PREFLOP, FLOP, TURN, RIVER};

    BuildStats stats;
    for (uint64_t i = 0; i < n_samples; ++i) {
        if (i > 0 && i % 100'000 == 0) {
            cerr << "[canonical_map] " << kindLabel(kind) << " sampled " << i << '/'
                 << n_samples << '\n';
        }

        const Stage stage = k_stages[stage_rng.uniform64() % 4];
        const int nb = nCardsOnStage(stage);

        vector<Hand> hands;
        vector<uint8_t> board5;
        sampler.sampleCards(hands, board5);
        vector<uint8_t> board(board5.begin(), board5.begin() + nb);

        if (isSingleHandKind(kind)) {
            recordDeal(map, kind, {hands[0]}, board, stats);
        } else {
            recordDeal(map, kind, hands, board, stats);
        }
    }

    stats.n_entries = map.size();
    return stats;
}

BuildStats buildSingleHandMapFull(CanonMap& map, MapKind kind) {
    if (!isSingleHandKind(kind)) {
        throw invalid_argument("canonical_map: buildSingleHandMapFull called with multihand kind");
    }

    vector<uint8_t> full_deck(52);
    iota(full_deck.begin(), full_deck.end(), 0);

    const vector<bool> no_dead(52, false);
    vector<vector<uint8_t>> all_hands;
    vector<uint8_t> empty_cur;
    generateCombinations(all_hands, 2, no_dead, full_deck, 0, empty_cur);

    BuildStats stats;

    for (size_t hi = 0; hi < all_hands.size(); ++hi) {
        if (hi % 100 == 0 || hi + 1 == all_hands.size()) {
            cerr << "[canonical_map] " << kindLabel(kind) << " progress " << hi + 1 << '/'
                 << all_hands.size() << " hands\n";
        }

        const Hand hand{all_hands[hi][0], all_hands[hi][1]};

        vector<bool> dead_after_hand(52, false);
        flagBurnedCards(dead_after_hand, all_hands[hi]);

        for (int nb : pokerCommunitySizes(1)) {
            vector<vector<uint8_t>> boards;
            vector<uint8_t> cur_board;
            generateCombinations(
                boards,
                static_cast<size_t>(nb),
                dead_after_hand,
                full_deck,
                0,
                cur_board
            );

            for (const vector<uint8_t>& board : boards) {
                recordDeal(map, kind, {hand}, board, stats);
            }
        }
    }

    stats.n_entries = map.size();
    return stats;
}

void enumerateMultihandDealsRec(
    size_t n_players,
    int n_community,
    size_t player_idx,
    vector<Hand>& hands,
    vector<bool>& dead,
    const vector<uint8_t>& full_deck,
    MapKind kind,
    CanonMap& map,
    BuildStats& stats
) {
    if (player_idx == n_players) {
        vector<vector<uint8_t>> boards;
        vector<uint8_t> cur_board;
        generateCombinations(
            boards,
            static_cast<size_t>(n_community),
            dead,
            full_deck,
            0,
            cur_board
        );

        for (const vector<uint8_t>& board : boards) {
            recordDeal(map, kind, hands, board, stats);
        }
        return;
    }

    vector<vector<uint8_t>> hand_combs;
    vector<uint8_t> cur_hand;
    generateCombinations(hand_combs, 2, dead, full_deck, 0, cur_hand);

    for (const vector<uint8_t>& cards : hand_combs) {
        hands[player_idx] = Hand{cards[0], cards[1]};
        vector<bool> dead_next = dead;
        flagBurnedCards(dead_next, cards);
        enumerateMultihandDealsRec(
            n_players,
            n_community,
            player_idx + 1,
            hands,
            dead_next,
            full_deck,
            kind,
            map,
            stats
        );
    }
}

BuildStats buildMultihandMapFull(CanonMap& map, MapKind kind) {
    if (isSingleHandKind(kind)) {
        throw invalid_argument("canonical_map: buildMultihandMapFull called with single-hand kind");
    }

    vector<uint8_t> full_deck(52);
    iota(full_deck.begin(), full_deck.end(), 0);
    vector<bool> no_dead(52, false);

    BuildStats stats;
    for (int nb : pokerCommunitySizes(k_multihand_players)) {
        cerr << "[canonical_map] " << kindLabel(kind) << " n_players=" << k_multihand_players
             << " n_community=" << nb << '\n';
        vector<Hand> hands(k_multihand_players);
        enumerateMultihandDealsRec(
            k_multihand_players,
            nb,
            0,
            hands,
            no_dead,
            full_deck,
            kind,
            map,
            stats
        );
    }

    stats.n_entries = map.size();
    return stats;
}

BuildStats buildMap(CanonMap& map, MapKind kind, uint64_t n_samples) {
    if (n_samples > 0) {
        return buildMapSampled(map, kind, n_samples);
    }
    if (isSingleHandKind(kind)) {
        return buildSingleHandMapFull(map, kind);
    }
    return buildMultihandMapFull(map, kind);
}

struct ModeSpec {
    MapKind kind;
    string default_filename;
    bool enabled = false;
};

void generateOne(
    const filesystem::path& path,
    MapKind kind,
    uint64_t n_samples,
    bool write_output
) {
    const uint8_t n_players = isSingleHandKind(kind) ? 1 : static_cast<uint8_t>(k_multihand_players);
    cerr << "[generate_canonical_map] building " << kindLabel(kind)
         << " n_players=" << int(n_players)
         << " samples=" << n_samples << " ...\n";

    CanonMap map;
    const BuildStats stats = buildMap(map, kind, n_samples);

    const double avg_us = stats.n_deals > 0
        ? (stats.canonical_seconds / static_cast<double>(stats.n_deals)) * 1e6
        : 0.0;
    cout << kindLabel(kind) << ": " << stats.n_deals << " canonical calls took "
         << stats.canonical_seconds << " s (avg " << avg_us << " us/call)\n";

    if (write_output) {
        writeMap(path, kind, n_players, map);
        cout << kindLabel(kind) << ": wrote " << stats.n_entries << " entries -> "
             << path.string() << '\n';
    }
}

}  // namespace

int main(int argc, char** argv) {
    uint64_t n_samples = 0;
    bool gen_shsd = false;
    bool gen_mhsd = false;
    bool gen_shsi = false;
    bool gen_mhsi = false;
    bool no_output = false;
    string output_dir = ".";

    CLI::App app{"Generate canonical-form reference maps (gtl flat_hash_map serialized)"};
    app.add_option("-n,--samples", n_samples, "Random deals to sample (0 = full enumeration)")
        ->check(CLI::NonNegativeNumber);
    app.add_option("-o,--output-dir", output_dir, "Output directory")
        ->default_val(".");
    app.add_flag("--no-output", no_output, "Time canonical calls only; do not write map files");
    app.add_flag("--shsd", gen_shsd, "Single-hand stage-dependent map");
    app.add_flag("--mhsd", gen_mhsd, "Multihand stage-dependent map");
    app.add_flag("--shsi", gen_shsi, "Single-hand stage-independent map");
    app.add_flag("--mhsi", gen_mhsi, "Multihand stage-independent map");
    CLI11_PARSE(app, argc, argv);

    // No explicit type flag means generate every type.
    if (!gen_shsd && !gen_shsi && !gen_mhsd && !gen_mhsi) {
        gen_shsd = gen_shsi = gen_mhsd = gen_mhsi = true;
    }

    const vector<ModeSpec> modes = {
        {MapKind::SHSD, "canonical_shsd.bin", gen_shsd},
        {MapKind::SHSI, "canonical_shsi.bin", gen_shsi},
        {MapKind::MHSD, "canonical_mhsd.bin", gen_mhsd},
        {MapKind::MHSI, "canonical_mhsi.bin", gen_mhsi},
    };

    const filesystem::path dir = filesystem::path(output_dir);
    vector<pair<MapKind, filesystem::path>> selected;
    for (const ModeSpec& mode : modes) {
        if (mode.enabled) {
            selected.emplace_back(mode.kind, dir / mode.default_filename);
        }
    }

    try {
        if (!no_output) {
            for (const auto& [kind, path] : selected) {
                if (filesystem::exists(path)) {
                    throw runtime_error(
                        "output file already exists (use --no-output to skip writing): "
                        + path.string()
                    );
                }
            }
        }

        for (const auto& [kind, path] : selected) {
            generateOne(path, kind, n_samples, !no_output);
        }
        return 0;
    } catch (const exception& e) {
        cerr << "FAIL: " << e.what() << '\n';
        return 1;
    }
}
