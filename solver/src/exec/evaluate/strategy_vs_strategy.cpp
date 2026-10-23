#include "solver/serialization/game_header.h"
#include "solver/serialization/serialization_utils.h"
#include "solver/game_node/round_node.h"
#include "solver/metrics/cluster_strategy_interface.h"
#include "solver/metrics/matchup_strategies_ranged.h"
#include "solver/metrics/strategy_interface.h"
#include "solver/serialization/game_info.h"
#include "solver/misc_utils/log_utils.h"
#include "solver/misc_utils/ostream_format_guard.h"
#include "solver/mixed_cards_node/mc_tree_builder.h"
// TODO: CardsClusterKeyMap and TwoPlayerEquityMap are outdated, replace them with
// CardsClusterKeyDirectCache and FirstPlayerEquityCache built via precomputeCanonCache /
// precomputeEquityCache (solver/exec/precompute_caches.h), as strategy_vs_exploit.cpp does
#include "solver/mixed_cards_node/range_cards_data.h"
#include "solver/round_cards/equity_calc.h"
#include "solver/straregy_key/cards_cluster_map.h"
#include "hand_data/card.h"

#include <CLI/CLI.hpp>

#include <array>
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

using namespace std;

namespace {

using namespace mixed_cards;

constexpr uint64_t kProgressLogEvery = 100000;

using SKey = ClusterStrategyInterface::SKey;

struct CliOpts {
    string strategy_a_path;
    string strategy_b_path;
    string game_info_path;
    optional<string> equity_data_dir;
    bool no_turn_eq = false;
    optional<string> mc_tree_cache_file;
    bool mp = false;
};

optional<int> parseCli(int argc, char** argv, CliOpts& opts) {
    CLI::App app{
        "strategy_vs_strategy — compare two strategy checkpoints with MatchupStrategiesRanged "
        "and report the advantage strategy B has over strategy A."
    };
    app.add_option(
        "--strategy-a",
        opts.strategy_a_path,
        "Path to baseline strategy checkpoint (regret_data_*.bin)"
    )
        ->required();
    app.add_option(
        "--strategy-b",
        opts.strategy_b_path,
        "Path to challenger strategy checkpoint (regret_data_*.bin)"
    )
        ->required();
    app.add_option(
        "--game-info",
        opts.game_info_path,
        "Path to game_info.json (or directory containing it)"
    )
        ->required();
    app.add_option(
        "--equity-data",
        opts.equity_data_dir,
        "Optional equity data root (flop_mph_data/, ...); same as strategy_vs_exploit --equity-data"
    );
    app.add_flag(
        "--no-turn-eq",
        opts.no_turn_eq,
        "With --equity-data: do not load turn_mph_data (large/slow); flop (+ optional preflop) tables only"
    );
    app.add_flag(
        "--mp",
        opts.mp,
        "Forwarded to MatchupStrategiesRanged::compute (OpenMP when enabled in build)"
    );
    app.add_option(
        "--mc-tree-cache",
        opts.mc_tree_cache_file,
        "Optional mixed-cards tree cache path (load or build once per process)"
    );

    try {
        app.parse(argc, argv);
    } catch (const CLI::ParseError& e) {
        return app.exit(e);
    }
    return nullopt;
}

void logMatchupEvs(const MatchupStrategiesRanged& matchup) {
    OstreamFormatGuard guard(cout);
    const auto& evs = matchup.getEVs();
    for (int p = 0; p < matchup.nPlayers(); ++p) {
        cout << "p" << p << "=" << fixed << setprecision(3) << evs.at(p) << " ";
    }
}

void checkMetadata(const GameInfo& g) {
    if (!g.betting_rules.has_value()) {
        throw runtime_error("strategy_vs_strategy: game_info must include betting_rules");
    }
    if (!g.flop_cards.has_value()) {
        throw runtime_error("strategy_vs_strategy: game_info requires board.flop (three cards)");
    }
    if (g.turn_card != Card::NOT_SET) {
        throw runtime_error("strategy_vs_strategy: game_info must not set board.turn (flop-only root)");
    }
    if (g.river_card != Card::NOT_SET) {
        throw runtime_error("strategy_vs_strategy: game_info must not set board.river (flop-only root)");
    }
    if (g.hand_data.size() != 2) {
        throw runtime_error("strategy_vs_strategy: two alive seats required");
    }
    for (const auto& [_, entry] : g.hand_data) {
        if (!holds_alternative<HandRange>(entry)) {
            throw runtime_error("strategy_vs_strategy: frozen_hand not supported (use range per seat)");
        }
    }
}

shared_ptr<MixedCardsRoundNode> loadMixedCardsTree(
    const GameInfo& meta,
    const string& mc_tree_cache_file
) {
    MixedCardsGameTreeData loaded = SerializationUtils::readMixedNodesTreeFromFile(
        mc_tree_cache_file
    );

    double stack_bb = game_info_utils::getStartingStackBb(meta);
    int starting_stack_bb_int = int(lround(stack_bb));
    if (double(starting_stack_bb_int) != stack_bb) {
        throw runtime_error("strategy_vs_strategy: starting_stack_bb_int conversion precision loss");
    }

    const GameHeader expected_game_header = {
        meta.num_players,
        starting_stack_bb_int,
        *meta.betting_rules
    };

    if (loaded.game_header != expected_game_header) {
        throw runtime_error(
            "strategy_vs_strategy: mixed tree cache GameHeader mismatch vs game_info "
            "(n_players, starting_stack_bb, or betting_rules differ)"
        );
    }

    return loaded.root;
}

shared_ptr<MixedCardsRoundNode> buildMixedCardsTree(
    const GameInfo& meta
) {
    shared_ptr<ActionIdAsChipsMapper> action_mapper =
        make_shared<ActionIdAsChipsMapper>(*meta.betting_rules);

    shared_ptr<const RoundNode> round_root =
        game_info_utils::buildRootRoundNode(
            meta, action_mapper
        );

    TreeBuilder builder;
    return builder.build(
        0, // no fixed-hand players
        round_root,
        log_utils::logTreeBuildFn,
        kProgressLogEvery
    );
}

unordered_map<int, HandRange> preflopRangesFromMeta(const GameInfo& meta) {
    unordered_map<int, HandRange> out;
    for (const auto& [seat, entry] : meta.hand_data) {
        out[seat] = get<HandRange>(entry);
    }
    return out;
}

shared_ptr<ClusterStrategyInterface> loadStrategyCheckpoint(
    const filesystem::path& checkpoint_path,
    const shared_ptr<CardsClusterKeyMap>& cluster_cards_keys_map
) {
    ifstream in(checkpoint_path, ios::binary);
    if (!in) {
        throw runtime_error("strategy_vs_strategy: failed to open " + checkpoint_path.string());
    }

    auto cumulative_map =
        SerializationUtils::deserializeCumulativeStrategyMap<SKey>(in);
    return make_shared<ClusterStrategyInterface>(
        std::move(cumulative_map),
        cluster_cards_keys_map
    );
}

}  // namespace

double runMatchup(
    const GameInfo& meta,
    const shared_ptr<MixedCardsRoundNode>& mixed_root,
    const shared_ptr<ClusterStrategyInterface>& strategy_a,
    const shared_ptr<ClusterStrategyInterface>& strategy_b,
    shared_ptr<IEquityMap> equity_map,
    bool mp
);

int main(int argc, char** argv) {
    CliOpts cli{};
    if (optional<int> cli_exit = parseCli(argc, argv, cli)) {
        return *cli_exit;
    }

    if (cli.equity_data_dir) {
        EquityCalc::initializeDataFolder(
            filesystem::path(*cli.equity_data_dir),
            cli.no_turn_eq
        );
    } else {
        EquityCalc::initialize(nullopt, nullopt, nullopt);
    }

    const filesystem::path strategy_a_path(cli.strategy_a_path);
    const filesystem::path strategy_b_path(cli.strategy_b_path);
    const filesystem::path game_info_path(cli.game_info_path);

    const GameInfo meta = GameInfo::deserialize(game_info_path);
    checkMetadata(meta);

    shared_ptr<MixedCardsRoundNode> mixed_root;
    if (cli.mc_tree_cache_file) {
        mixed_root = loadMixedCardsTree(meta, *cli.mc_tree_cache_file);
    } else {
        mixed_root = buildMixedCardsTree(meta);
    }

    auto cards_cluster_map = make_shared<CardsClusterMap>(
        CardsClusterMap::readCardsClusterMap(meta.cluster_maps_path)
    );
    auto cluster_cards_keys_map = make_shared<CardsClusterKeyMap>(cards_cluster_map);

    {
        OstreamFormatGuard guard(cout);
        cout << "strategy_vs_strategy:" << "\n";
        cout << "  strategy_a=" << strategy_a_path << "\n";
        cout << "  strategy_b=" << strategy_b_path << "\n";
        cout << "  game_info=" << game_info_path << "\n";
        cout << "  n_players=" << meta.num_players << " ";
        cout << "  big_blind_chips=" << meta.big_blind_chips << " ";
        cout << "  cluster_maps_path=" << meta.cluster_maps_path << "\n";
        cout << "  starting_stack_bb=";
        cout << fixed << setprecision(3) << game_info_utils::getStartingStackBb(meta) << "\n";
    }

    const auto t0 = chrono::steady_clock::now();

    auto strategy_a = loadStrategyCheckpoint(strategy_a_path, cluster_cards_keys_map);
    auto strategy_b = loadStrategyCheckpoint(strategy_b_path, cluster_cards_keys_map);

    shared_ptr<IEquityMap> equity_map = make_shared<TwoPlayerEquityMap>();

    runMatchup(
        meta,
        mixed_root,
        strategy_a,
        strategy_b,
        equity_map,
        cli.mp
    );

    const auto t1 = chrono::steady_clock::now();
    cout << "strategy_vs_strategy: wall_s=" << chrono::duration<double>(t1 - t0).count() << "\n";
    return 0;
}


double runMatchup(
    const GameInfo& meta,
    const shared_ptr<MixedCardsRoundNode>& mixed_root,
    const shared_ptr<ClusterStrategyInterface>& strategy_a,
    const shared_ptr<ClusterStrategyInterface>& strategy_b,
    shared_ptr<IEquityMap> equity_map,
    bool mp
) {
    vector<int> alive_seats;
    for (const auto& [seat, _] : meta.hand_data) {
        alive_seats.push_back(seat);
    }
    sort(alive_seats.begin(), alive_seats.end());

    array<uint8_t, 3> flop_cards = meta.flop_cards.value();
    unordered_map<int, HandRange> preflop_ranges = preflopRangesFromMeta(meta);

    unordered_map<int, double> seat_evs;
    for (int strategy_b_seat : alive_seats) {
        unordered_map<int, shared_ptr<StrategyInterface>> policies;
        for (int seat : alive_seats) {
            policies[seat] = strategy_a;
        }
        policies[strategy_b_seat] = strategy_b;

        MatchupStrategiesRanged matchup(
            meta.num_players,
            policies,
            mixed_root,
            preflop_ranges,
            flop_cards,
            equity_map
        );

        cout << endl;
        cout << "strategy_b_seat=" << strategy_b_seat << endl;

        const chrono::steady_clock::time_point t_compute0 = chrono::steady_clock::now();
        matchup.compute(mp);
        const double compute_s =
            chrono::duration<double>(chrono::steady_clock::now() - t_compute0).count();

        {
            OstreamFormatGuard guard(cout);
            logMatchupEvs(matchup);
            cout << "compute_s=" << setprecision(4) << compute_s;
            cout << "\n" << flush;
        }

        seat_evs[strategy_b_seat] = matchup.getEVs().at(strategy_b_seat);

        cout << endl;
        cout << "Final results for p" << strategy_b_seat << " vs strategy A: " << endl;
        logMatchupEvs(matchup);
        cout << " strategy_hits=" << log_utils::formatLongInt(matchup.getStrategyHits());
        cout << " strategy_misses=" << log_utils::formatLongInt(matchup.getStrategyMisses()) << endl;
    }

    cout << endl;
    cout << "Final results for all seats: " << endl;
    double raw_advantage_sum = 0.0;
    for (int alive_seat : alive_seats) {
        raw_advantage_sum += seat_evs[alive_seat];
        OstreamFormatGuard guard(cout);
        cout << "seat " << alive_seat;
        cout << " ev=" << fixed << setprecision(6) << seat_evs[alive_seat] << "\n";
    }
    double n = double(alive_seats.size());
    double raw_advantage = raw_advantage_sum / n;
    double dead_blind_bb = game_info_utils::blindValueDeadPlayers(meta);
    double corrected_advantage = (raw_advantage_sum - dead_blind_bb) / n;
    {
        OstreamFormatGuard guard(cout);
        cout << "strategy B advantage over A (raw): " << fixed << setprecision(6) << raw_advantage << "\n";
        cout << "strategy B advantage over A (blind-corrected): " << corrected_advantage << "\n";
    }
    cout << endl;

    return raw_advantage;
}