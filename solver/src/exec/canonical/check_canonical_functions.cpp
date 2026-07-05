// Verify current canonical-form implementation against saved reference maps.
//
// Usage:
//   canonical_check_canonical_functions_solver_exec
//       --shsd data/canonical_backup/canonical_shsd.bin ...

#include "solver/exec/canonical_map_file.h"

#include "gtl/phmap_dump.hpp"

#include <CLI/CLI.hpp>

#include <filesystem>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

using namespace std;
using namespace canonical_map;

namespace {

struct CheckStats {
    uint64_t n_checked = 0;
    uint64_t n_mismatch = 0;
    uint64_t n_key_mismatch = 0;
};

struct MapHeader {
    MapKind kind = MapKind::SHSD;
    uint8_t n_players = 1;
};

pair<MapHeader, CanonMap> readMap(const filesystem::path& path) {
    if (!filesystem::exists(path)) {
        throw runtime_error("canonical_map: file not found: " + path.string());
    }

    gtl::BinaryInputArchive ar(path.string().c_str());

    detail::MapFileHeader file_header{};
    ar.loadBinary(&file_header);
    if (file_header.magic != detail::k_map_magic) {
        throw runtime_error("canonical_map: bad magic (expected CANMAPv4): " + path.string());
    }

    CanonMap map;
    if (!ar.loadBinary(&map)) {
        throw runtime_error("canonical_map: phmap_load failed: " + path.string());
    }

    MapHeader header;
    header.kind = static_cast<MapKind>(file_header.kind);
    header.n_players = file_header.n_players;
    return {header, std::move(map)};
}

pair<vector<Hand>, vector<uint8_t>> unpackDealFromKey(
    MapKind kind,
    size_t n_players,
    const MapKey& key
) {
    const size_t n_hands = isSingleHandKind(kind) ? 1 : n_players;
    const size_t n_board = nCardsOnStage(static_cast<Stage>(key.stage));
    const size_t expected_n_cards = 2 * n_hands + n_board;
    if (key.n_cards != expected_n_cards) {
        throw invalid_argument(
            "canonical_map: key card count " + to_string(key.n_cards)
            + " != expected " + to_string(expected_n_cards)
        );
    }

    vector<Hand> hands;
    hands.reserve(n_hands);
    for (size_t i = 0; i < n_hands; ++i) {
        hands.emplace_back(key.cards[2 * i], key.cards[2 * i + 1]);
    }

    vector<uint8_t> board(key.cards.begin() + 2 * n_hands, key.cards.begin() + key.n_cards);
    return {hands, board};
}

CheckStats checkMapEntries(
    const CanonMap& map,
    MapKind kind,
    size_t n_players
) {
    CheckStats stats;

    for (const auto& [key, expected] : map) {
        ++stats.n_checked;
        const auto [hands, board] = unpackDealFromKey(kind, n_players, key);

        const MapKey recomputed_key = makeMapKey(hands, board);
        if (recomputed_key != key) {
            ++stats.n_key_mismatch;
            if (stats.n_key_mismatch <= 5) {
                cerr << "[check] key mismatch stage=" << int(key.stage)
                     << " n_cards=" << int(key.n_cards) << '\n';
            }
            continue;
        }

        const uint64_t actual = canonicalValueForDeal(kind, hands, board);
        if (actual != expected) {
            ++stats.n_mismatch;
            if (stats.n_mismatch <= 5) {
                cerr << "[check] mismatch stage=" << int(key.stage)
                     << " n_cards=" << int(key.n_cards)
                     << " map=" << expected << " current=" << actual << '\n';
            }
        }
    }

    return stats;
}

struct CheckResult {
    MapKind kind;
    filesystem::path path;
    MapHeader header;
    CheckStats stats;
};

CheckResult checkOne(const filesystem::path& path) {
    const auto [header, map] = readMap(path);

    const size_t expected_n_players = isSingleHandKind(header.kind) ? 1 : k_multihand_players;
    if (header.n_players != expected_n_players) {
        throw runtime_error(
            path.string() + ": " + kindLabel(header.kind) + " map header n_players="
            + to_string(header.n_players) + " != expected " + to_string(expected_n_players)
        );
    }

    cerr << "[check_canonical_functions] checking " << kindLabel(header.kind)
         << " (" << map.size() << " entries) from " << path.string() << " ...\n";

    CheckResult result;
    result.kind = header.kind;
    result.path = path;
    result.header = header;
    result.stats = checkMapEntries(map, header.kind, expected_n_players);
    return result;
}

}  // namespace

int main(int argc, char** argv) {
    optional<string> shsd_path;
    optional<string> mhsd_path;
    optional<string> shsi_path;
    optional<string> mhsi_path;

    CLI::App app{"Check canonical-form implementation against saved reference maps"};
    app.add_option("--shsd", shsd_path, "Single-hand stage-dependent map path");
    app.add_option("--mhsd", mhsd_path, "Multihand stage-dependent map path");
    app.add_option("--shsi", shsi_path, "Single-hand stage-independent map path");
    app.add_option("--mhsi", mhsi_path, "Multihand stage-independent map path");
    CLI11_PARSE(app, argc, argv);

    vector<pair<MapKind, optional<string>>> requested = {
        {MapKind::SHSD, shsd_path},
        {MapKind::MHSD, mhsd_path},
        {MapKind::SHSI, shsi_path},
        {MapKind::MHSI, mhsi_path},
    };

    vector<filesystem::path> paths;
    for (const auto& [kind, path_opt] : requested) {
        if (path_opt.has_value()) {
            paths.emplace_back(*path_opt);
        }
    }

    if (paths.empty()) {
        cerr << "Provide at least one of --shsd --mhsd --shsi --mhsi\n";
        return 2;
    }

    try {
        uint64_t total_mismatch = 0;
        uint64_t total_key_mismatch = 0;
        uint64_t total_checked = 0;

        for (const filesystem::path& path : paths) {
            const CheckResult result = checkOne(path);
            total_mismatch += result.stats.n_mismatch;
            total_key_mismatch += result.stats.n_key_mismatch;
            total_checked += result.stats.n_checked;

            cout << kindLabel(result.kind) << ": checked=" << result.stats.n_checked
                 << " mismatch=" << result.stats.n_mismatch
                 << " key_mismatch=" << result.stats.n_key_mismatch << '\n';
        }

        const bool ok = total_mismatch == 0 && total_key_mismatch == 0;
        cout << "\noverall: checked=" << total_checked
             << " mismatch=" << total_mismatch
             << " key_mismatch=" << total_key_mismatch
             << " -> " << (ok ? "PASS" : "FAIL") << '\n';
        return ok ? 0 : 1;
    } catch (const exception& e) {
        cerr << "FAIL: " << e.what() << '\n';
        return 1;
    }
}
