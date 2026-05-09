#include "solver/binary_utils/game_header.h"
#include "solver/binary_utils/serialization_utils.h"
#include "solver/game_node/action_id_as_chips_rules.h"
#include "solver/game_node/round_node.h"
#include "solver/mccfr/hollow_mccfr.h"
#include "solver/metrics/cluster_strategy_interface.h"
#include "solver/metrics/evaluate_strategies.h"
#include "solver/misc_utils/game_info.h"
#include "solver/hollow_node/progress.h"
#include "solver/mixed_cards_node/mc_tree_builder.h"
#include "solver/round_cards/card_sampler.h"
#include "solver/round_cards/equity_calc.h"
#include "solver/straregy_key/cards_cluster_map.h"

#include "hand_data/card.h"
#include "hand_data/stage.h"

#include <CLI/CLI.hpp>

#include <algorithm>
#include <omp.h>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iostream>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <tuple>
#include <unordered_map>
#include <vector>

using namespace std;

namespace {

using std::placeholders::_1;

constexpr const char* kGameInformationDir = "game_information";
constexpr const char* kStrategyDir = "strategy";
constexpr const char* kRegretPrefix = "regret_data_";
constexpr const char* kRegretSuffix = ".bin";

/// Log `TreeBuildProgress` from `mixed_cards::TreeBuilder` every this many round-node visits.
constexpr uint64_t kTreeBuildProgressEveryRoundNodes = 50000;

void logMixedCardsTreeBuildProgress(int run, int n_samples, const TreeBuildProgress& p) {
    const double sec = chrono::duration<double>(
        chrono::steady_clock::now() - p.start_time
    ).count();
    cerr << "[tree build sample " << (run + 1) << "/" << n_samples << "] "
         << "round_nodes_visited=" << p.round_nodes_visited
         << " terminal_nodes_built=" << p.terminal_nodes_built
         << " decision_nodes_built=" << p.decision_nodes_built
         << " chance_nodes_built=" << p.chance_nodes_built
         << " skip_hand_deal_nodes_built=" << p.skip_hand_deal_nodes_built
         << " pending_stack_size=" << p.pending_stack_size
         << " elapsed_s=" << fixed << setprecision(1) << sec << "\n"
         << flush;
}

void assertMetadataFlopOnlyRoot(const GameInfo& g) {
    if (!g.flop_cards.has_value()) {
        throw runtime_error("evaluate_strategies: game bundle requires board.flop (three cards)");
    }
    if (g.turn_card != Card::NOT_SET) {
        throw runtime_error("evaluate_strategies: bundle must not set board.turn (flop-root line)");
    }
    if (g.river_card != Card::NOT_SET) {
        throw runtime_error("evaluate_strategies: bundle must not set board.river (flop-root line)");
    }
}

double startingStackBbFromGameInfo(const GameInfo& g) {
    if (g.big_blind_chips <= 0) {
        throw runtime_error("evaluate_strategies: big_blind_chips must be positive");
    }
    if (holds_alternative<int64_t>(g.starting_stacks_chips)) {
        const int64_t s = get<int64_t>(g.starting_stacks_chips);
        return static_cast<double>(s) / static_cast<double>(g.big_blind_chips);
    }
    const auto& stacks = get<vector<int64_t>>(g.starting_stacks_chips);
    if (static_cast<int>(stacks.size()) != g.num_players) {
        throw runtime_error("evaluate_strategies: starting_stacks_chips length mismatch");
    }
    const int64_t s0 = stacks.front();
    for (int64_t s : stacks) {
        if (s != s0) {
            throw runtime_error("evaluate_strategies: uniform starting stacks required");
        }
    }
    return static_cast<double>(s0) / static_cast<double>(g.big_blind_chips);
}

void logStartingStacksBbBeforeBlinds(double starting_stack_bb) {
    const ios::fmtflags saved = cout.flags();
    cout << "evaluate_strategies: starting_stacks_bb (before blinds, before any action): " << fixed
         << setprecision(3) << starting_stack_bb << "\n";
    cout.flags(saved);
}

void logTwoSampledHands(const vector<Hand>& hands) {
    cerr << "evaluate_strategies: sampled hands: ";
    for (const Hand& hand : hands) {
        cerr << hand.sorted().toString() << " | ";
    }
    cerr << endl;
}

vector<int> deadSeatIndices(const GameInfo& g) {
    unordered_map<int, bool> alive;
    alive.reserve(g.hand_data.size());
    for (const auto& [seat, _] : g.hand_data) {
        alive.emplace(seat, true);
    }
    vector<int> dead;
    dead.reserve(static_cast<size_t>(max(0, g.num_players - static_cast<int>(alive.size()))));
    for (int i = 0; i < g.num_players; ++i) {
        if (!alive.contains(i)) {
            dead.push_back(i);
        }
    }
    return dead;
}

CardSampler makeSamplerFromGameInfo(const GameInfo& g, uint64_t seed) {
    int n_players = g.num_players;
    
    vector<optional<HandRange>> hand_ranges(n_players, nullopt);

    for (const auto& [seat, entry] : g.hand_data) {
        if (const auto* range_entry = get_if<HandRange>(&entry)) {
            hand_ranges[seat] = *range_entry;
        }

        if (holds_alternative<Hand>(entry)) {
            throw runtime_error("evaluate_strategies: frozen hand not supported");
        }
    }

    CardSampler sampler(hand_ranges, seed);

    if (!g.flop_cards.has_value()) {
        throw runtime_error("evaluate_strategies: flop required for sampler");
    }
    sampler.freezeFlop(*g.flop_cards);
    return sampler;
}

tuple<shared_ptr<const RoundNode>, shared_ptr<mixed_cards::CardsData>> buildFromSampledHands(
    const GameInfo& g,
    const shared_ptr<ActionIdAsChipsMapper>& mapper,
    const vector<Hand>& sampled_hands_all_players,
    bool log_players
) {
    assertMetadataFlopOnlyRoot(g);

    unordered_map<int, PlayerHandEntry> alive_player_hand_slots = g.hand_data;

    vector<int> dead_players;
    for (int i = 0; i < g.num_players; ++i) {
        if (!alive_player_hand_slots.contains(i)) {
            dead_players.push_back(i);
        }
    }

    const double stack_bb = startingStackBbFromGameInfo(g);
    const vector<int>& preflop = g.voluntary_action_history[PREFLOP];

    shared_ptr<const RoundNode> cur = RoundNode::applyInitialActions(
        stack_bb,
        g.num_players,
        mapper,
        sampled_hands_all_players,
        preflop,
        *g.flop_cards
    );

    if (cur->getType() != GameNode::Type::Decision) {
        throw runtime_error("evaluate_strategies: expected flop betting decision after replay");
    }
    if (cur->getRoundView().getCurrentStage() != Stage::FLOP) {
        throw runtime_error("evaluate_strategies: expected mixed tree root on FLOP");
    }

    if (log_players) {
        // log dead and alive players
        cout << "evaluate_strategies: dead players: ";
        for (int player : dead_players) {
            cout << player << " ";
        }
        cout << endl;
        cout << "evaluate_strategies: alive players: ";
        for (const auto& [player, _] : alive_player_hand_slots) {
            cout << player << " ";
        }
        cout << endl;
    }

    shared_ptr<mixed_cards::CardsData> cards_data =
        make_shared<mixed_cards::CardsData>(
            g.num_players, dead_players, *g.flop_cards
        );
    cards_data->setAllHands(sampled_hands_all_players);

    return {std::move(cur), std::move(cards_data)};
}

vector<int> aliveSeatIndicesHandDataOrder(const GameInfo& g) {
    vector<int> seats;
    seats.reserve(g.hand_data.size());
    for (const auto& [seat, _] : g.hand_data) {
        seats.push_back(seat);
    }
    sort(seats.begin(), seats.end());
    return seats;
}

uint64_t splitMix64Scalar(uint64_t z) {
    z += UINT64_C(0x9e3779b97f4a7c15);
    z = (z ^ (z >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    z = (z ^ (z >> 27)) * UINT64_C(0x94d049bb133111eb);
    return z ^ (z >> 31);
}

uint64_t samplerSeedForRun(uint64_t base_seed, int run) {
    const uint64_t run_u = static_cast<uint64_t>(run);
    const uint64_t tagged =
        base_seed ^ UINT64_C(0x243f6a8885a308d3) ^ (run_u << 32) ^ (run_u * UINT64_C(0xd6e8feb86659fd93));
    return splitMix64Scalar(tagged);
}

shared_ptr<mixed_cards::MixedCardsRoundNode> loadOrBuildMixedCardsTree(
    int n_samples,
    const GameInfo& meta,
    const shared_ptr<const RoundNode>& round_root,
    const shared_ptr<mixed_cards::CardsData>& cards_data,
    const optional<string>& mc_tree_cache_file,
    const GameHeader& expected_game_header,
    int starting_stack_bb_int
) {
    if (mc_tree_cache_file) {
        const filesystem::path cache_path(*mc_tree_cache_file);
        error_code fsec;
        if (filesystem::exists(cache_path, fsec)) {
            MixedCardsGameTreeData loaded =
                SerializationUtils::readMixedNodesTreeFromFile(cache_path.string(), cards_data);
            if (!(loaded.game_header == expected_game_header)) {
                throw runtime_error(
                    "mc_tree_cache: GameHeader mismatch vs current bundle (n_players, starting_stack_bb, "
                    "or betting_rules differ)"
                );
            }
            if (!loaded.root) {
                throw runtime_error("mc_tree_cache: file contained zero nodes (empty root)");
            }
            cerr << "[tree] loaded mixed_cards tree from cache " << cache_path << " (reused for all samples)\n"
                 << flush;
            return std::move(loaded.root);
        }

        mixed_cards::TreeBuilder builder;
        shared_ptr<mixed_cards::MixedCardsRoundNode> mixed_root = builder.build(
            round_root,
            cards_data,
            bind(logMixedCardsTreeBuildProgress, 0, n_samples, _1),
            kTreeBuildProgressEveryRoundNodes
        );

        error_code mkdir_ec;
        const filesystem::path parent = cache_path.parent_path();
        if (!parent.empty()) {
            filesystem::create_directories(parent, mkdir_ec);
        }
        SerializationUtils::writeMixedNodesTreeToFile(
            cache_path.string(),
            meta.num_players,
            starting_stack_bb_int,
            *meta.betting_rules,
            mixed_root
        );
        cerr << "[tree] wrote mixed_cards cache " << cache_path << " (reused for all samples)\n" << flush;
        return mixed_root;
    }

    mixed_cards::TreeBuilder builder;
    return builder.build(
        round_root,
        cards_data,
        bind(logMixedCardsTreeBuildProgress, 0, n_samples, _1),
        kTreeBuildProgressEveryRoundNodes
    );
}

struct SeatEvalTotals {
    vector<double> seat_ev;
    size_t strategy_hits = 0;
    size_t strategy_misses = 0;
};

SeatEvalTotals evaluateStrategiesForAllSeats(
    const GameInfo& meta,
    const shared_ptr<mixed_cards::MixedCardsRoundNode>& mixed_root,
    const shared_ptr<ClusterStrategyInterface<EvaluateStrategies::CI>>& trained
) {
    using CI = EvaluateStrategies::CI;
    const vector<int> alive_seats = aliveSeatIndicesHandDataOrder(meta);
    const int n_players = meta.num_players;

    SeatEvalTotals out;
    out.seat_ev.assign(static_cast<size_t>(n_players), 0.0);

    for (const int strategy_seat : alive_seats) {
        unordered_map<int, shared_ptr<StrategyInterface<CI>>> policies;
        policies.reserve(static_cast<size_t>(n_players));
        for (int p = 0; p < n_players; ++p) {
            policies.emplace(p, nullptr);
        }
        policies[strategy_seat] = trained;

        EvaluateStrategies eval(n_players, mixed_root, std::move(policies));
        const vector<double> ev = eval.evaluate();
        out.strategy_hits += eval.getStrategyHits();
        out.strategy_misses += eval.getStrategyMisses();
        out.seat_ev[static_cast<size_t>(strategy_seat)] = ev[static_cast<size_t>(strategy_seat)];
    }
    return out;
}

SeatEvalTotals runOneEvaluateStrategiesSample(
    int run,
    int n_samples,
    uint64_t base_seed,
    const GameInfo& meta,
    const shared_ptr<ActionIdAsChipsMapper>& mapper,
    const shared_ptr<ClusterStrategyInterface<EvaluateStrategies::CI>>& trained,
    CardSampler& sampler,
    shared_ptr<mixed_cards::MixedCardsRoundNode>& mixed_root,
    shared_ptr<mixed_cards::CardsData>& cards_data,
    const optional<string>& mc_tree_cache_file,
    const GameHeader& expected_game_header,
    int starting_stack_bb_int,
    bool quiet
) {
    sampler.seed(samplerSeedForRun(base_seed, run));

    vector<Hand> sampled_hands;
    vector<uint8_t> community;
    sampler.sampleCards(sampled_hands, community);
    if (!quiet) {
        logTwoSampledHands(sampled_hands);
    }

    if (!mixed_root) {
        shared_ptr<const RoundNode> round_root;
        tie(round_root, cards_data) = buildFromSampledHands(meta, mapper, sampled_hands, !quiet);
        mixed_root = loadOrBuildMixedCardsTree(
            n_samples,
            meta,
            round_root,
            cards_data,
            mc_tree_cache_file,
            expected_game_header,
            starting_stack_bb_int
        );
    } else {
        cards_data->setAllHands(sampled_hands);
    }

    return evaluateStrategiesForAllSeats(meta, mixed_root, trained);
}

optional<filesystem::path> findLatestRegretSnapshot(const filesystem::path& strategy_dir) {
    error_code ec;
    if (!filesystem::is_directory(strategy_dir, ec)) {
        return nullopt;
    }
    optional<int> best_iter;
    optional<filesystem::path> best_path;
    for (const auto& ent : filesystem::directory_iterator(strategy_dir, ec)) {
        if (ec) {
            break;
        }
        const string name = ent.path().filename().string();
        const size_t pre_len = strlen(kRegretPrefix);
        const size_t suf_len = strlen(kRegretSuffix);
        if (name.size() < pre_len + 8 + suf_len) {
            continue;
        }
        if (name.compare(0, pre_len, kRegretPrefix) != 0) {
            continue;
        }
        if (name.compare(name.size() - suf_len, suf_len, kRegretSuffix) != 0) {
            continue;
        }
        const string iter_str = name.substr(pre_len, 8);
        int iter = 0;
        const char* const first = iter_str.data();
        const char* const last = first + iter_str.size();
        const auto parsed = std::from_chars(first, last, iter);
        if (parsed.ptr != last || parsed.ec != std::errc{}) {
            continue;
        }
        if (!best_iter || iter > *best_iter) {
            best_iter = iter;
            best_path = ent.path();
        }
    }
    return best_path;
}

struct CliOpts {
    string bundle_dir;
    optional<string> equity_data_dir;
    bool no_turn_eq = false;
    optional<string> mc_tree_cache_file;
    int n_samples = 100;
    uint64_t base_seed = 1;
    bool mp = false;
    int omp_threads = 0;
    bool all = false;
};

optional<int> iterationFromRegretFileName(const string& name) {
    const size_t pre_len = strlen(kRegretPrefix);
    const size_t suf_len = strlen(kRegretSuffix);
    if (name.size() < pre_len + 8 + suf_len) {
        return nullopt;
    }
    if (name.compare(0, pre_len, kRegretPrefix) != 0) {
        return nullopt;
    }
    if (name.compare(name.size() - suf_len, suf_len, kRegretSuffix) != 0) {
        return nullopt;
    }
    const string iter_str = name.substr(pre_len, 8);
    int iter = 0;
    const char* const first = iter_str.data();
    const char* const last = first + iter_str.size();
    const auto parsed = std::from_chars(first, last, iter);
    if (parsed.ptr != last || parsed.ec != std::errc{}) {
        return nullopt;
    }
    return iter;
}

vector<pair<int, filesystem::path>> listRegretSnapshotsSorted(const filesystem::path& strategy_dir) {
    error_code ec;
    if (!filesystem::is_directory(strategy_dir, ec)) {
        return {};
    }
    vector<pair<int, filesystem::path>> out;
    for (const auto& ent : filesystem::directory_iterator(strategy_dir, ec)) {
        if (ec) {
            break;
        }
        const string name = ent.path().filename().string();
        const optional<int> iter = iterationFromRegretFileName(name);
        if (!iter) {
            continue;
        }
        out.emplace_back(*iter, ent.path());
    }
    sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    return out;
}

int parseCli(int argc, char** argv, CliOpts& opts) {
    CLI::App app{
        "evaluate_strategies — load latest postflop regret snapshot from a hollow_mccfr_track_postflop "
        "bundle, build mixed-cards trees from sampled deals (fixed flop from bundle), and estimate "
        "per-seat values when only that seat plays the loaded strategy and everyone else is uniform. "
        "Cluster maps are read from cluster_maps_path in game_information/game_info.json (same as training)."
    };
    app.add_option(
           "-b,--bundle",
           opts.bundle_dir,
           "Bundle root written by hollow_mccfr_track_postflop (contains game_information/, strategy/)"
    )
        ->required();
    app.add_option(
           "-n,--samples",
           opts.n_samples,
           "Number of independent two-hand samples (same flop as bundle)"
    )
        ->check(CLI::PositiveNumber)
        ->default_val(100);
    app.add_option("--equity-data", opts.equity_data_dir, "Equity data root (optional; same as other execs)");
    app.add_flag(
        "--no-turn-eq",
        opts.no_turn_eq,
        "With --equity-data: do not load turn_mph_data (large/slow); flop (+ optional preflop) tables only"
    );
    app.add_option("--seed", opts.base_seed, "RNG base seed for CardSampler")->default_val(1);
    app.add_flag(
        "--mp",
        opts.mp,
        "Enable OpenMP parallel evaluation across independent samples (much less logging; requires OpenMP build)"
    );
    app.add_flag(
        "--all",
        opts.all,
        "Evaluate all regret_data_*.bin checkpoints vs uniform opponents (same sampled deals for all); "
        "suppress per-run logs and print absolute mean EV per seat per checkpoint at the end."
    );
    app.add_option(
           "--threads",
           opts.omp_threads,
           "With --mp: number of OpenMP threads (0 = OpenMP default)"
    )
        ->check(CLI::NonNegativeNumber)
        ->default_val(0);
    app.add_option(
        "--mc-tree-cache",
        opts.mc_tree_cache_file,
        "Optional mixed-cards tree file (8-byte magic MCXMIXED + version + tree). If the file exists, load "
        "it after verifying GameHeader; if missing, build then write the cache. The tree is loaded or built "
        "once per process and reused for all samples; hole cards are supplied each sample via the shared "
        "CardsData (wire format does not embed deals)."
    );

    CLI11_PARSE(app, argc, argv);
    return 0;
}

int run(const CliOpts& opts) {
    const filesystem::path bundle(opts.bundle_dir);
    const filesystem::path gi_dir = bundle / kGameInformationDir;
    const filesystem::path strat_dir = bundle / kStrategyDir;

    GameInfo meta = GameInfo::deserialize(gi_dir);
    const filesystem::path clusters_dir = meta.cluster_maps_path;

    if (opts.equity_data_dir) {
        EquityCalc::initializeFromEquityDataRoot(
            filesystem::path(*opts.equity_data_dir),
            opts.no_turn_eq
        );
    } else {
        EquityCalc::initialize(nullopt, nullopt, nullopt);
    }

    auto cluster_map = make_shared<CardsClusterMap>(
        CardsClusterMap::readCardsClusterMap(clusters_dir)
    );

    if (!meta.betting_rules.has_value()) {
        cerr << "game_info.json must include betting_rules (same bundle as postflop training)\n";
        return 1;
    }
    auto mapper = make_shared<ActionIdAsChipsMapper>(*meta.betting_rules);

    const double starting_stack_bb = startingStackBbFromGameInfo(meta);
    const int starting_stack_bb_int = static_cast<int>(std::lround(starting_stack_bb));
    const GameHeader expected_game_header{
        meta.num_players,
        starting_stack_bb_int,
        *meta.betting_rules
    };

    logStartingStacksBbBeforeBlinds(starting_stack_bb);

    cout << "Bundle: " << bundle << "\n";
    cout << "Clusters (from bundle game_info.json): " << clusters_dir << "\n";
    cout << "Samples per seat estimate: " << opts.n_samples << "\n";
    cout << "Multiprocess/OpenMP: " << (opts.mp ? "on" : "off") << "\n";

    const int N = opts.n_samples;

    const auto t0 = chrono::steady_clock::now();

    // Pre-sample all deals once so MP/SP can evaluate the exact same hands.
    vector<vector<Hand>> presampled_hands;
    presampled_hands.resize(static_cast<size_t>(N));
    CardSampler sampler = makeSamplerFromGameInfo(meta, samplerSeedForRun(opts.base_seed, 0));
    for (int run = 0; run < N; ++run) {
        sampler.seed(samplerSeedForRun(opts.base_seed, run));
        vector<uint8_t> community;
        sampler.sampleCards(presampled_hands[static_cast<size_t>(run)], community);
    }

    using CI = EvaluateStrategies::CI;

    optional<filesystem::path> single_regret_path;
    vector<pair<int, filesystem::path>> checkpoints;
    if (!opts.all) {
        single_regret_path = findLatestRegretSnapshot(strat_dir);
        if (!single_regret_path) {
            cerr << "No regret_data_*.bin snapshots under " << strat_dir << "\n";
            return 1;
        }
        cout << "Latest strategy snapshot: " << *single_regret_path << "\n";
    } else {
        checkpoints = listRegretSnapshotsSorted(strat_dir);
        if (checkpoints.empty()) {
            cerr << "No regret_data_*.bin snapshots under " << strat_dir << "\n";
            return 1;
        }
        cout << "Checkpoints: " << checkpoints.size() << " snapshots\n";
    }

    auto loadTrainedFromSnapshot = [&](const filesystem::path& p) {
        ifstream regret_in(p, ios::binary);
        if (!regret_in) {
            throw runtime_error("Failed to open " + p.string());
        }
        StrategyRegretMap<HollowMCCFR::SKey> regret_map =
            SerializationUtils::deserializeStrategyRegretMap<HollowMCCFR::SKey>(
                regret_in
            );
        return make_shared<ClusterStrategyInterface<CI>>(std::move(regret_map), cluster_map);
    };

    auto evalOneTrained = [&](const shared_ptr<ClusterStrategyInterface<CI>>& trained) {
        vector<double> sum_value(static_cast<size_t>(meta.num_players), 0.0);
        size_t strategy_hits_total = 0;
        size_t strategy_misses_total = 0;

        if (!opts.mp) {
            shared_ptr<mixed_cards::CardsData> cards_data;
            shared_ptr<mixed_cards::MixedCardsRoundNode> mixed_root;

            for (int run = 0; run < N; ++run) {
                const bool quiet = opts.all;
                vector<Hand> sampled_hands = presampled_hands[static_cast<size_t>(run)];

                if (!quiet) {
                    logTwoSampledHands(sampled_hands);
                }

                if (!mixed_root) {
                    shared_ptr<const RoundNode> round_root;
                    tie(round_root, cards_data) = buildFromSampledHands(
                        meta, mapper, sampled_hands, /*log_players=*/!quiet
                    );
                    mixed_root = loadOrBuildMixedCardsTree(
                        N,
                        meta,
                        round_root,
                        cards_data,
                        opts.mc_tree_cache_file,
                        expected_game_header,
                        starting_stack_bb_int
                    );
                } else {
                    cards_data->setAllHands(sampled_hands);
                }

                const SeatEvalTotals batch = evaluateStrategiesForAllSeats(meta, mixed_root, trained);
                strategy_hits_total += batch.strategy_hits;
                strategy_misses_total += batch.strategy_misses;
                for (size_t s = 0; s < sum_value.size(); ++s) {
                    sum_value[s] += batch.seat_ev[s];
                }

                if (!opts.all) {
                    const auto now = chrono::steady_clock::now();
                    const double sec = chrono::duration<double>(now - t0).count();
                    const double pct = (100.0 * static_cast<double>(run + 1)) / static_cast<double>(N);
                    const ios::fmtflags saved = cout.flags();
                    cout << "[progress] run " << (run + 1) << "/" << N << " (" << fixed << setprecision(1) << pct
                         << "%) elapsed_s=" << setprecision(3) << sec << " strategy_hits=" << strategy_hits_total
                         << " strategy_misses=" << strategy_misses_total << "\n";
                    cout.flags(saved);
                    cout << flush;
                }
            }
        } else {
            if (!opts.mc_tree_cache_file) {
                throw runtime_error("evaluate_strategies: --mp requires --mc-tree-cache (to load per-thread trees)");
            }
            if (opts.omp_threads > 0) {
                omp_set_num_threads(opts.omp_threads);
            }

            const vector<int> dead_players = deadSeatIndices(meta);
            const filesystem::path cache_path(*opts.mc_tree_cache_file);

            // Ensure a valid mixed tree cache exists (build it once if missing), using run 0.
            {
                shared_ptr<const RoundNode> round_root;
                shared_ptr<mixed_cards::CardsData> cards_data;
                tie(round_root, cards_data) = buildFromSampledHands(
                    meta, mapper, presampled_hands[0], /*log_players=*/false
                );
                (void)loadOrBuildMixedCardsTree(
                    N,
                    meta,
                    round_root,
                    cards_data,
                    opts.mc_tree_cache_file,
                    expected_game_header,
                    starting_stack_bb_int
                );
            }

            mutex merge_mu;
            int done = 0;

            #pragma omp parallel for schedule(dynamic)
            for (int run = 0; run < N; ++run) {
                auto cards_data = make_shared<mixed_cards::CardsData>(
                    meta.num_players,
                    dead_players,
                    *meta.flop_cards
                );
                cards_data->setAllHands(presampled_hands[static_cast<size_t>(run)]);

                MixedCardsGameTreeData loaded = SerializationUtils::readMixedNodesTreeFromFile(
                    cache_path.string(),
                    cards_data
                );
                if (!(loaded.game_header == expected_game_header)) {
                    throw runtime_error(
                        "evaluate_strategies: mixed tree cache GameHeader mismatch vs bundle (n_players, "
                        "starting_stack_bb, or betting_rules differ)"
                    );
                }

                const SeatEvalTotals batch = evaluateStrategiesForAllSeats(meta, loaded.root, trained);

                {
                    lock_guard<mutex> lk(merge_mu);
                    strategy_hits_total += batch.strategy_hits;
                    strategy_misses_total += batch.strategy_misses;
                    for (size_t s = 0; s < sum_value.size(); ++s) {
                        sum_value[s] += batch.seat_ev[s];
                    }
                    ++done;

                    if (!opts.all) {
                        const int every = max(1, N / 20);
                        if (done == N || (done % every) == 0) {
                            const auto now = chrono::steady_clock::now();
                            const double sec = chrono::duration<double>(now - t0).count();
                            const double pct = (100.0 * static_cast<double>(done)) / static_cast<double>(N);
                            const ios::fmtflags saved = cout.flags();
                            cout << "[progress] run " << done << "/" << N << " (" << fixed << setprecision(1) << pct
                                 << "%) elapsed_s=" << setprecision(3) << sec << " strategy_hits=" << strategy_hits_total
                                 << " strategy_misses=" << strategy_misses_total << "\n";
                            cout.flags(saved);
                            cout << flush;
                        }
                    }
                }
            }
        }

        SeatEvalTotals out;
        out.seat_ev.assign(static_cast<size_t>(meta.num_players), 0.0);
        for (int seat = 0; seat < meta.num_players; ++seat) {
            out.seat_ev[static_cast<size_t>(seat)] =
                sum_value[static_cast<size_t>(seat)] / static_cast<double>(N);
        }
        out.strategy_hits = strategy_hits_total;
        out.strategy_misses = strategy_misses_total;
        return out;
    };

    if (!opts.all) {
        auto trained = loadTrainedFromSnapshot(*single_regret_path);
        const SeatEvalTotals mean = evalOneTrained(trained);

        cout << "\n=== Final mean EV (bb) per seat — advantage of the trained strategy over uniform strategy, for each seat ===\n";
        for (int seat = 0; seat < meta.num_players; ++seat) {
            cout << "  seat " << seat << ": " << mean.seat_ev[static_cast<size_t>(seat)] << "\n";
        }
        cout << "\n=== Strategy lookups (trained policy at decision nodes; miss → uniform over children) ===\n";
        cout << "  hits: " << mean.strategy_hits << "\n";
        cout << "  misses: " << mean.strategy_misses << "\n";
        const auto t1 = chrono::steady_clock::now();
        cout << "Total wall time: " << chrono::duration<double>(t1 - t0).count() << " s\n";
        return 0;
    }

    vector<pair<int, SeatEvalTotals>> results;
    results.reserve(checkpoints.size());
    for (const auto& [iter, path] : checkpoints) {
        auto trained = loadTrainedFromSnapshot(path);
        const SeatEvalTotals mean = evalOneTrained(trained);
        results.emplace_back(iter, mean);
    }

    cout << "\n=== Mean EV (bb) per seat vs uniform, by checkpoint ===\n";
    for (const auto& [iter, mean] : results) {
        cout << "iter " << iter << "  ev=[";
        for (int seat = 0; seat < meta.num_players; ++seat) {
            if (seat) {
                cout << ", ";
            }
            cout << fixed << setprecision(6) << mean.seat_ev[static_cast<size_t>(seat)];
        }
        cout << "]  hits=" << mean.strategy_hits << " misses=" << mean.strategy_misses << "\n";
    }

    const auto t1 = chrono::steady_clock::now();
    cout << "Total wall time: " << chrono::duration<double>(t1 - t0).count() << " s\n";
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    CliOpts opts{};
    if (int cli_rc = parseCli(argc, argv, opts)) {
        return cli_rc;
    }
    return run(opts);
}
