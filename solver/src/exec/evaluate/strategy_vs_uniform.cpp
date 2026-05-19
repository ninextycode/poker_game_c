#include "solver/serialization/game_header.h"
#include "solver/serialization/serialization_utils.h"
#include "solver/game_node/round_node.h"
#include "solver/metrics/cluster_strategy_interface.h"
#include "solver/metrics/matchup_strategies.h"
#include "solver/metrics/strategy_interface.h"
#include "solver/serialization/game_info.h"
#include "solver/misc_utils/log_utils.h"
#include "solver/misc_utils/ostream_format_guard.h"
#include "solver/misc_utils/regret_snapshot_paths.h"
#include "solver/mixed_cards_node/mc_tree_builder.h"
#include "solver/round_cards/equity_calc.h"
#include "solver/straregy_key/cards_cluster_map.h"
#include "solver/metrics/strategy_interface.h"
#include "hand_data/card.h"
#include "hand_data/stage.h"

#include <CLI/CLI.hpp>

#include <array>
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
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

constexpr const char* kGameInformationDir = "game_information";
constexpr const char* kStrategyDir = "strategy";

using SKey = ClusterStrategyInterface::SKey;

void logMatchupEvs(const MatchupStrategies& matchup) {
    OstreamFormatGuard guard(cout);
    const auto& evs = matchup.getEVs();
    for (int p = 0; p < matchup.nPlayers(); ++p) {
        cout << "p" << p << "=" << fixed << setprecision(3) << evs.at(p) << " ";
    }
}

void checkMetadata(const GameInfo& g) {
    if (!g.betting_rules.has_value()) {
        throw runtime_error("strategy_vs_uniform: game_info must include betting_rules");
    }
    if (!g.flop_cards.has_value()) {
        throw runtime_error("strategy_vs_uniform: game bundle requires board.flop (three cards)");
    }
    if (g.turn_card != Card::NOT_SET) {
        throw runtime_error("strategy_vs_uniform: bundle must not set board.turn (flop-only root)");
    }
    if (g.river_card != Card::NOT_SET) {
        throw runtime_error("strategy_vs_uniform: bundle must not set board.river (flop-only root)");
    }
    if (g.hand_data.size() != 2) {
        throw runtime_error("strategy_vs_uniform: two alive seats required");
    }
    for (const auto& [_, entry] : g.hand_data) {
        if (!holds_alternative<HandRange>(entry)) {
            throw runtime_error("strategy_vs_uniform: frozen_hand not supported (use range per seat)");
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
        throw runtime_error("strategy_vs_uniform: starting_stack_bb_int conversion precision loss");
    }

    const GameHeader expected_game_header = {
        meta.num_players,
        starting_stack_bb_int,
        *meta.betting_rules
    };

    if (loaded.game_header != expected_game_header) {
        throw runtime_error(
            "strategy_vs_uniform: mixed tree cache GameHeader mismatch vs bundle "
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
        meta.hand_data.size(),
        round_root,
        log_utils::logTreeBuildFn,
        kProgressLogEvery
    );
}


struct EvalResults {
    vector<double> seat_ev;
    size_t strategy_hits = 0;
    size_t strategy_misses = 0;
};

unordered_map<int, HandRange> preflopRangesFromMeta(const GameInfo& meta) {
    unordered_map<int, HandRange> out;
    for (const auto& [seat, entry] : meta.hand_data) {
        out[seat] = get<HandRange>(entry);
    }
    return out;
}

vector<int> sortedAliveSeats(const GameInfo& g) {
    vector<int> seats;
    seats.reserve(g.hand_data.size());
    for (const auto& [seat, _] : g.hand_data) {
        seats.push_back(seat);
    }
    sort(seats.begin(), seats.end());
    return seats;
}


struct CliOpts {
    string strategy_data_dir;
    optional<string> equity_data_dir;
    bool no_turn_eq = false;
    optional<string> mc_tree_cache_file;
    bool mp = false;
    optional<int> max_samples;
    bool all = false;
    bool intermediate_logs = true;
    int compute_step = 1000;
};

void parseCli(int argc, char** argv, CliOpts& opts) {
    CLI::App app{
        "strategy_vs_uniform — load a postflop bundle, build a mixed-cards tree, and estimate per-seat EV "
        "when only that seat plays the loaded strategy (others uniform). Joint hole-card mass is from "
        "game_info hand ranges via MatchupStrategies (no outer Monte Carlo deals)."
    };
    app.add_option(
        "-b,--strategy-data",
        opts.strategy_data_dir,
        "Bundle root (contains game_information/, strategy/ with regret_data_*.bin)"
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
        "Forwarded to MatchupStrategies::sampleCompute (OpenMP over joint hands when enabled in build)"
    );
    app.add_flag(
        "--all",
        opts.all,
        "Evaluate every regret snapshot in the bundle"
    );
    app.add_option(
        "--max-samples",
        opts.max_samples,
        "Cap inner sampleCompute iterations per checkpoint (omit to run until joint hands are exhausted)"
    )
        ->check(CLI::PositiveNumber);
    app.add_option(
        "--compute-step",
        opts.compute_step,
        "Batch size passed to MatchupStrategies::sampleCompute each inner iteration"
    )
        ->check(CLI::PositiveNumber);
    app.add_option(
        "--mc-tree-cache",
        opts.mc_tree_cache_file,
        "Optional mixed-cards tree cache path (load or build once per process)"
    );

    bool no_intermediate_logs = false;
    app.add_flag(
        "--no-intermediate-logs",
        no_intermediate_logs,
        "Do not log intermediate results (only final results)"
    );

    // TODO fix --help
    try {
        app.parse(argc, argv);
        opts.intermediate_logs = !no_intermediate_logs;
    } catch (const CLI::ParseError& e) {
        throw runtime_error("strategy_vs_uniform: CLI parse error");
    }
}

}  // namespace

void processSnapshot(
    const GameInfo& meta,
    const shared_ptr<MixedCardsRoundNode>& mixed_root,
    const shared_ptr<CardsClusterKeyMap>& cluster_cards_keys_map,
    int training_iter,
    const filesystem::path& strategy_path,
    bool mp,
    shared_ptr<mc::IEquityMap> equity_map,
    size_t max_samples = numeric_limits<size_t>::max(),
    bool intermediate_logs = true,
    size_t compute_step = 1000
);

int main(int argc, char** argv) {
    CliOpts cli{};
    parseCli(argc, argv, cli);

    if (cli.equity_data_dir) {
        EquityCalc::initializeDataFolder(
            filesystem::path(*cli.equity_data_dir),
            cli.no_turn_eq
        );
    } else {
        EquityCalc::initialize(nullopt, nullopt, nullopt);
    }

    const filesystem::path root_dir(cli.strategy_data_dir);
    const filesystem::path strat_dir = root_dir / kStrategyDir;

    vector<pair<filesystem::path, int>> snapshots = regret_snapshot::getSnapshots(strat_dir);
    if (snapshots.empty()) {
        cerr << "strategy_vs_uniform: no regret_data_########.bin under " << strat_dir << "\n";
        return 1;
    }
    if (!cli.all) {
        snapshots = {snapshots.back()};
    }

    const filesystem::path gi_dir = root_dir / kGameInformationDir;
    const GameInfo meta = GameInfo::deserialize(gi_dir);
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
        cout << "strategy_vs_uniform:" << "\n";
        cout << "  data_dir=" << cli.strategy_data_dir << "\n";
        cout << "  n_players=" << meta.num_players << " ";
        cout << "  big_blind_chips=" << meta.big_blind_chips << " ";
        cout << "  cluster_maps_path=" << meta.cluster_maps_path << "\n";
        cout << "  starting_stack_bb=";
        cout << fixed << setprecision(3) << game_info_utils::getStartingStackBb(meta) << "\n";
    }

    const auto t0 = chrono::steady_clock::now();

    cout << "number of checkpoints to process: " << snapshots.size() << "\n";

    size_t max_samples = numeric_limits<size_t>::max();
    if (cli.max_samples) {
        max_samples = *cli.max_samples;
    }

    shared_ptr<mc::IEquityMap> equity_map = make_shared<mc::TwoPlayerEquityMap>();

    for (const auto& [strategy_path, training_iter] : snapshots) {
        processSnapshot(
            meta, mixed_root,
            cluster_cards_keys_map,
            training_iter,
            strategy_path,
            cli.mp,
            equity_map,
            max_samples,
            cli.intermediate_logs,
            static_cast<size_t>(cli.compute_step)
        );
    }

    const auto t1 = chrono::steady_clock::now();
    cout << "strategy_vs_uniform: wall_s=" << chrono::duration<double>(t1 - t0).count() << "\n";
    return 0;
}


void processSnapshot(
    const GameInfo& meta,
    const shared_ptr<MixedCardsRoundNode>& mixed_root,
    const shared_ptr<CardsClusterKeyMap>& cluster_cards_keys_map,
    int training_iter,
    const filesystem::path& strategy_path,
    bool mp,
    shared_ptr<mc::IEquityMap> equity_map,
    size_t max_samples,
    bool intermediate_logs,
    size_t compute_step
) {
    const auto empty_policy = make_shared<EmptyPolicyStrategy>();

    ifstream strategy_in(strategy_path, ios::binary);

    auto cumulative_strategy_map =
        SerializationUtils::deserializeCumulativeStrategyMap<SKey>(strategy_in);

    auto strategy_interface = make_shared<ClusterStrategyInterface>(
        std::move(cumulative_strategy_map),
        cluster_cards_keys_map
    );

    unordered_map<int, HandRange> preflop_ranges = preflopRangesFromMeta(meta);

    vector<int> alive_seats;
    for (const auto& [seat, _] : meta.hand_data) {
        alive_seats.push_back(seat);
    }
    sort(alive_seats.begin(), alive_seats.end());

    unordered_map<int, double> seat_evs;

    cout << "strategy_vs_uniform: iter=" << training_iter << " file=" << strategy_path.filename() << endl;

    for (int target_seat : alive_seats) {
        unordered_map<int, shared_ptr<StrategyInterface>> policies;
        for (int live_seat : alive_seats) {
            policies[live_seat] = empty_policy;
        }
        policies[target_seat] = strategy_interface;

        MatchupStrategies matchup(
            meta.num_players,
            policies,
            mixed_root,
            preflop_ranges,
            *meta.flop_cards,
            equity_map
        );

        size_t per_matchup_sampled = matchup.nSamplesRemaining();
        per_matchup_sampled = min(per_matchup_sampled, max_samples);

        if (intermediate_logs) {
            cout << endl;
            cout << "target_seat=" << target_seat << endl;
        }

        for (size_t i = 0; i < per_matchup_sampled; i += compute_step) {
            if (intermediate_logs) {
                cout << "sample " << i << "/" << per_matchup_sampled << " " << flush;
            }
            
            const chrono::steady_clock::time_point t_sample0 = chrono::steady_clock::now();
            matchup.sampleCompute(compute_step, mp);
            const double sample_s = chrono::duration<double>(chrono::steady_clock::now() - t_sample0).count();

            if (intermediate_logs) {
                OstreamFormatGuard guard(cout);
                logMatchupEvs(matchup);
                cout << "sample_compute_s=" << setprecision(4) << sample_s;
                cout << "\n" << flush;
            }
        }
        
        seat_evs[target_seat] = matchup.getEVs().at(target_seat);

        if (intermediate_logs) {
            cout << endl;
            cout << "Final results for p" << target_seat << " vs uniform: " << endl;
            logMatchupEvs(matchup);
            cout << " strategy_hits=" << log_utils::formatLongInt(matchup.getStrategyHits());
            cout << " strategy_misses=" << log_utils::formatLongInt(matchup.getStrategyMisses()) << endl;
        }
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
        cout << "new strategy advantage (raw): " << fixed << setprecision(6) << raw_advantage << "\n";
        cout << "new strategy advantage (blind-corrected): " << corrected_advantage << "\n";
    }
    cout << endl;
}