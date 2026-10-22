#include "solver/exec/bet_rules.h"
#include "solver/exec/precompute_caches.h"
#include "solver/exec/postflop_deal_ranges.h"
#include "solver/game_node/action_id_as_chips_rules.h"
#include "solver/mccfr/bucketed_cfr_data.h"
#include "solver/mccfr/parallel_mccfr.h"
#include "solver/mccfr/parallel_mccfr_run_info.h"
#include "solver/misc_utils/log_utils.h"
#include "solver/misc_utils/regret_snapshot_paths.h"
#include "solver/serialization/serialization_utils.h"
#include "solver/hollow_node/hollow_tree_builder.h"
#include "solver/straregy_key/cards_cluster_map.h"
#include "solver/game_node/round_node.h"
#include "solver/round_cards/canonical_cards_cache.h"
#include "solver/round_cards/cards_key_cache_direct.h"
#include "solver/round_cards/equity_calc.h"
#include "solver/round_cards/hand_range.h"
#include "solver/serialization/game_info.h"
#include "hand_data/card.h"
#include "hand_data/stage.h"

#include <CLI/CLI.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <chrono>
#include <cstring>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <optional>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>
#include <vector>
#include <omp.h>

using namespace std;
using namespace hollow_mccfr;

namespace {

/// Layout under `-o/--output-dir` (output root): tree, regret snapshots, portable game bundle.
constexpr const char* kTreeSubdir = "tree";
constexpr const char* kStrategySubdir = "strategy";
constexpr const char* kGameInformationSubdir = "game_information";
constexpr const char* kKeyRegistriesSubdir = "key_registries";
constexpr const char* kTreeFileName = "game_tree_postflop.bin";
constexpr const char* kActionKeyRegistryFileName = "action_key_registry.bin";
constexpr const char* kCardsKeyRegistryFileName = "cards_key_registry.bin";

struct RegretMetrics {
    // map-backed store: entries; slab-backed store: slots touched by at least one update,
    // so the column stays comparable across the two layouts
    size_t num_infosets = 0;
    // slab-backed store only: every preallocated slot, visited or not
    size_t num_slots = 0;
    double avg_positive_regret = 0.0;
    double max_regret = 0.0;
    double min_regret = 0.0;
    int total_actions = 0;
};

struct CliOpts {
    int n_iterations = 100000;
    int save_every = 0;

    optional<string> equity_data_dir;

    string output_dir;
    bool force = false;

    bool continue_run = false;
    // initial parameters (must not be passed with --continue)
    optional<string> clusters_dir;
    optional<vector<string>> flop;
    optional<double> starting_stack_bb;
    bool full_tree = false;

    bool mp = false;
    bool no_turn_eq = false;
    bool is_help = false;

    optional<uint64_t> seed;
    size_t samples_per_sync = 1;
    size_t merge_groups = 0;
    bool metrics_json = false;
};

RegretMetrics getRegretMetrics(const StrategyRegretMap<SKey>& regret_data) {
    RegretMetrics metrics{};
    metrics.num_infosets = regret_data.size();

    double sum_positive = 0.0;
    bool have_regret = false;

    for (const auto& [_, regret] : regret_data) {
        const vector<double>& regret_sum = regret.getRegretSum();

        for (double r : regret_sum) {
            ++metrics.total_actions;

            if (r > 0) {
                sum_positive += r;
            }

            if (!have_regret) {
                metrics.max_regret = r;
                metrics.min_regret = r;
                have_regret = true;
            } else {
                metrics.max_regret = max(metrics.max_regret, r);
                metrics.min_regret = min(metrics.min_regret, r);
            }
        }
    }

    if (metrics.num_infosets > 0) {
        metrics.avg_positive_regret = sum_positive
            / static_cast<double>(metrics.num_infosets);
    }

    return metrics;
}

// Called once per logged step after run() returns, never inside the training loop,
// so the extra per-slot reads here cost nothing in run() wall time.
RegretMetrics getRegretMetrics(const BucketedCFRData& cfr_data) {
    RegretMetrics metrics{};
    metrics.num_slots = cfr_data.numInfosets();

    double sum_positive = 0.0;
    bool have_regret = false;

    for (const ActionBucket& bucket : cfr_data.actionBuckets()) {
        for (uint32_t cards_key_id = 0; cards_key_id < bucket.numCardsKeys(); ++cards_key_id) {
            span<const double> regret_values = bucket.getRegretValues(cards_key_id);
            span<const double> cum_strat = bucket.getCumStratNotNormValues(cards_key_id);

            // a visited slot has a non-zero cumulative strategy or a positive regret,
            // computed inside the pass that already reads every regret value
            bool visited = false;
            for (double c : cum_strat) {
                if (c != 0.0) { visited = true; break; }
            }

            for (double r : regret_values) {
                ++metrics.total_actions;

                if (r > 0) {
                    sum_positive += r;
                    visited = true;
                }

                if (!have_regret) {
                    metrics.max_regret = r;
                    metrics.min_regret = r;
                    have_regret = true;
                } else {
                    metrics.max_regret = max(metrics.max_regret, r);
                    metrics.min_regret = min(metrics.min_regret, r);
                }
            }

            if (visited) { ++metrics.num_infosets; }
        }
    }

    if (metrics.num_infosets > 0) {
        metrics.avg_positive_regret = sum_positive
            / static_cast<double>(metrics.num_infosets);
    }

    return metrics;
}

array<uint8_t, 3> parseFlopCards(vector<string> flop) {
    if (flop.size() != 1 && flop.size() != 3) {
        throw runtime_error("hollow_mccfr_track_postflop: expected 3 flop cards");
    }

    if (flop.size() == 1) {
        string flop_str = flop[0];
        vector<string> cards;
        if (flop_str.size() == 6) {
            cards = {
                flop_str.substr(0, 2),
                flop_str.substr(2, 2),
                flop_str.substr(4, 2)
            };
        } else {
            // split on commas
            stringstream ss(flop_str);
            string card;
            while (getline(ss, card, ',')) {
                cards.push_back(card);
            }
        }
        return parseFlopCards(cards);
    }
    
    array<uint8_t, 3> flop_cards;
    for (int i = 0; i < 3; ++i) {
        flop_cards[i] = Card::cardStringToIndex(flop[i]);
    }
    return flop_cards;
}

void initOutputRoot(const filesystem::path& out_path, bool force) {
    if (filesystem::exists(out_path)) {
        if (!filesystem::is_directory(out_path)) {
            throw runtime_error("hollow_mccfr_track_postflop: output path is not a directory");
        }

        if (!filesystem::is_empty(out_path) && !force) {
            throw runtime_error(
                "hollow_mccfr_track_postflop: output directory is not empty "
                "(use -f/--force to overwrite)"
            );
        }

        if (force) {
            filesystem::remove_all(out_path);
            cout << "Removed output directory (--force)" << endl;
        }
    }

    filesystem::create_directories(out_path);
}

void saveRegretData(
    const filesystem::path& output_dir, int iter,
    const StrategyRegretMap<SKey>& regret_data
) {
    string name = regret_snapshot::regretDataFileName(iter);
    const filesystem::path path = output_dir / name;
    ofstream out(path, ios::binary);
    if (!out) {
        throw runtime_error(
            "hollow_mccfr_track_postflop: failed to open regret snapshot for write: "
            + path.string()
        );
    }
    SerializationUtils::serializeStrategyRegretMap(regret_data, out);
}

pair<ActionKeyRegistry, shared_ptr<const CardsKeyRegistry>> buildAndSaveKeyRegistries(
    const filesystem::path& key_registries_dir,
    HollowActionNode& hollow_root,
    const vector<optional<HandRange>>& deal_ranges,
    shared_ptr<const ICardsClusterKeyMap> cluster_keys,
    span<const uint8_t> flop_cards
) {
    // the action registry assigns ids to the tree nodes; only export/import read it afterwards
    ActionKeyRegistry key_registry = ActionKeyRegistry::traverseTreeAssignIds(
        hollow_root
    );
    auto cards_registry = make_shared<const CardsKeyRegistry>(
        CardsKeyRegistry::buildRegistry(deal_ranges, cluster_keys, flop_cards)
    );
    key_registry.serialize(key_registries_dir / kActionKeyRegistryFileName);
    cards_registry->serialize(key_registries_dir / kCardsKeyRegistryFileName);
    return {std::move(key_registry), std::move(cards_registry)};
}


// The action registry still has to stamp its ids onto the freshly built tree nodes
pair<ActionKeyRegistry, shared_ptr<const CardsKeyRegistry>> loadKeyRegistries(
    const filesystem::path& key_registries_dir,
    HollowActionNode& hollow_root,
    shared_ptr<const ICardsClusterKeyMap> cluster_keys
) {
    ActionKeyRegistry key_registry = ActionKeyRegistry::deserialize(
        key_registries_dir / kActionKeyRegistryFileName
    );
    key_registry.assignExistingIdsToTree(hollow_root);
    // the cluster key map is not part of the payload, the freshly loaded map is attached
    auto cards_registry = make_shared<const CardsKeyRegistry>(
        CardsKeyRegistry::deserialize(
            key_registries_dir / kCardsKeyRegistryFileName, std::move(cluster_keys)
        )
    );
    return {std::move(key_registry), std::move(cards_registry)};
}

pair<ActionKeyRegistry, shared_ptr<const CardsKeyRegistry>> getKeyRegistries(
    bool continute_run,
    const filesystem::path& key_registries_dir,
    HollowActionNode& hollow_root,
    const vector<optional<HandRange>>& deal_ranges,
    shared_ptr<const ICardsClusterKeyMap> cluster_keys,
    span<const uint8_t> flop_cards
) {
    if (continute_run) {
        cout << "Loading key registries from " << key_registries_dir << endl;
        return loadKeyRegistries(
            key_registries_dir,
            hollow_root,
            cluster_keys
        );
    } else {
        cout << "Saving key registries to " << key_registries_dir << endl;
        return buildAndSaveKeyRegistries(
            key_registries_dir,
            hollow_root,
            deal_ranges,
            cluster_keys,
            flop_cards
        );
    }
}


void parsePostflopCli(int argc, char** argv, CliOpts& opts) {
    CLI::App app{
        "Hollow MCCFR — postflop root: fixed flop (CLI), weighted hole sampling, same regret loop as "
        "hollow_mccfr_track"
    };
    app.add_option("-n,--iterations", opts.n_iterations, "Number of card deals to run")
        ->default_val(100000)
        ->check(CLI::PositiveNumber);
    app.add_option(
        "-o,--output-dir",
        opts.output_dir,
        "Output root: subfolders \"tree\" (game tree .bin), \"strategy\" (regret snapshots), "
        "\"game_information\" (game_info.json + range bins). Same empty-dir / --force rules as hollow_mccfr_track."
    );

    app.add_option(
        "--flop",
        opts.flop,
        "Three flop cards: six rank+suit characters; spaces optional (e.g. As6h7c or \"As 6h 7c\")."
    )
        ->expected(-1);
    app.add_option(
        "--stack",
        opts.starting_stack_bb,
        "Starting stack in big blinds (default 20 when omitted)"
    )
        ->check(CLI::PositiveNumber);
    app.add_option(
        "-c,--clusters",
        opts.clusters_dir,
        "Directory passed to CardsClusterMap::readCardsClusterMap (same as training clusters)"
    );
    app.add_option(
        "--equity-data",
        opts.equity_data_dir,
        "Equity data root (optional; same as other execs)"
    );
    app.add_flag(
        "--no-turn-eq",
        opts.no_turn_eq,
        "With --equity-data: do not load turn_mph_data (large/slow); flop (+ optional preflop) tables only"
    );
    app.add_flag(
        "--continue",
        opts.continue_run,
        "Continue from a prior -o run (game_information/ + strategy/). Loads latest regret from --output-dir"
    );
    app.add_flag(
        "-f,--force",
        opts.force,
        "With --output-dir: delete all existing files and subdirectories in that folder before run"
    );
    app.add_flag(
        "--full-tree",
        opts.full_tree,
        "Serialize full hollow tree when writing header"
    );
    app.add_option(
        "-s,--save-every",
        opts.save_every,
        "Write snapshot every N card deals, zero to save only the last card deal sample"
    )
        ->check(CLI::NonNegativeNumber);
    app.add_flag(
        "--mp",
        opts.mp,
        "Enable OpenMP parallelization in ParallelHollowMCCFR::run"
    );
    app.add_option(
        "--seed",
        opts.seed,
        "Master RNG seed; reproducible for the same seed and thread count. Omit for a random seed"
    );
    app.add_option(
        "--samples-per-sync",
        opts.samples_per_sync,
        "Deal samples each worker runs before the next CFR reduction (default 1)"
    )->check(CLI::PositiveNumber);
    app.add_option(
        "--merge-groups",
        opts.merge_groups,
        "Merge-group count for parallel CFR reduction; 0 keeps serial reduction (default 0)"
    )->check(CLI::NonNegativeNumber);
    app.add_flag(
        "--metrics-json",
        opts.metrics_json,
        "Write machine-readable run info under run_info/ in the output directory"
    );

    try {
        app.parse(argc, argv);
    } catch (const CLI::CallForHelp& e) {
        opts.is_help = true;
        app.exit(e);
        return;
    } catch (const CLI::ParseError& e) {
        app.exit(e);
        return;
    }

    if (opts.is_help) {
        return;
    }

    if (opts.force && opts.continue_run) {
        throw runtime_error("hollow_mccfr_track_postflop: --force and --continue cannot be used together");
    }
    
    if (opts.output_dir.empty()) {
        throw runtime_error("hollow_mccfr_track_postflop: --output-dir is required");
    }

    if (opts.continue_run) {
        if (opts.flop.has_value()
            || opts.starting_stack_bb.has_value()
            || opts.full_tree
            || opts.clusters_dir.has_value()
        ) {
            throw runtime_error(
                "hollow_mccfr_track_postflop: --continue and initial parameters cannot be passed together"
            );
        }
        filesystem::path output_dir_path = filesystem::path(opts.output_dir);
        error_code ec;
        if (!filesystem::exists(output_dir_path, ec) || !filesystem::is_directory(output_dir_path)) {
            throw runtime_error("hollow_mccfr_track_postflop: --continue: output directory does not exist: " + output_dir_path.string());
        }

    } else {  // new run
        if (!opts.flop.has_value() || !opts.clusters_dir.has_value()) {
            throw runtime_error("hollow_mccfr_track_postflop: --flop and --clusters are required for a new run");
        }
        if (!opts.starting_stack_bb.has_value()) {
            opts.starting_stack_bb = 20.0;  // default
        }
    }    
}

} // namespace


int main(int argc, char** argv) {
    CliOpts opts{};
    parsePostflopCli(argc, argv, opts);
    if (opts.is_help) {
        return 0;
    }

    // 0 - SB, 1 - BB, 2 - UTG, 3 - MP, 4 - CO, 5 - BTN
    int n_players = 6;

    array<uint8_t, 3> flop_cards{};

    filesystem::path output_dir_path = filesystem::path(opts.output_dir);
    filesystem::path tree_dir = output_dir_path / kTreeSubdir;
    filesystem::path strategy_dir = output_dir_path / kStrategySubdir;
    filesystem::path game_information_dir = output_dir_path / kGameInformationSubdir;
    filesystem::path key_registries_dir = output_dir_path / kKeyRegistriesSubdir;

    // optionally we will try to load the flat regret data, then use it to build bucketed regret data
    optional<StrategyRegretMap<SKey>> loaded_regret_data;
    size_t latest_snapshot_idx = 0;
    GameInfo game_info;
    
    if (opts.continue_run) {
        filesystem::path checkpoint_gi = output_dir_path / kGameInformationSubdir;
        game_info = GameInfo::deserialize(checkpoint_gi);
        cout << "Loaded game information at " << checkpoint_gi << endl;
        
        flop_cards = *game_info.flop_cards;

        if (n_players != game_info.num_players) {
            throw runtime_error(
                "hollow_mccfr_track_postflop: number of players in game information "
                "must be " + to_string(n_players) + ", got " + to_string(game_info.num_players)
            );
        }
       
        filesystem::path checkpoint_strategy = output_dir_path / kStrategySubdir;
        
        auto snapshots = regret_snapshot::getSnapshots(checkpoint_strategy);
        if (snapshots.empty()) {
            throw runtime_error(
                "hollow_mccfr_track_postflop: no regret snapshots found under "
                 + checkpoint_strategy.string()
            );
        }
        filesystem::path latest_snapshot_path = snapshots.back().first;
        latest_snapshot_idx = snapshots.back().second;
        
        ifstream regret_in(latest_snapshot_path, ios::binary);
        loaded_regret_data =
            SerializationUtils::deserializeStrategyRegretMap<SKey>(regret_in);

        cout << "Loaded regret checkpoint " << latest_snapshot_path;
        cout << " (" << loaded_regret_data->size() << " infosets);";
        cout << " iteration continues from " << latest_snapshot_idx << endl;
    } else {
        flop_cards = parseFlopCards(*opts.flop);

        // init output directories
        initOutputRoot(output_dir_path, opts.force);
        for (auto& d : {tree_dir, strategy_dir, game_information_dir, key_registries_dir}) {
            filesystem::create_directories(d);
        }

        // init game info
        ActionIdAsChipsMapper::BetSizeRules bet_size_rules = defaultBetRules();
        filesystem::path clusters_path(*opts.clusters_dir);

        int open_3bb = 3 * RoundNode::BIG_BLIND_SIZE;
        int call_2bb = 2 * RoundNode::BIG_BLIND_SIZE;
        vector<int> preflop_bets{
            open_3bb, -1, -1, -1, -1, call_2bb
        };

        HandRange range_utg = HandRange::createRangeFromWeights(makeUtgOpenRangeWeights());
        HandRange range_bb = HandRange::createRangeFromWeights(makeBBCallCappedRangeWeights());

        game_info.cluster_maps_path = filesystem::absolute(clusters_path);
        game_info.num_players = n_players;
        game_info.small_blind_chips = RoundNode::SMALL_BLIND_SIZE;
        game_info.big_blind_chips = RoundNode::BIG_BLIND_SIZE;
        game_info.starting_stacks_chips = 
            int64_t(*opts.starting_stack_bb * RoundNode::BIG_BLIND_SIZE);
        game_info.flop_cards = flop_cards;
        game_info.betting_rules = bet_size_rules;
        game_info.voluntary_action_history = initialRoundActions();
        game_info.voluntary_action_history[PREFLOP] = preflop_bets;
        game_info.hand_data = {
            {1, PlayerHandEntry(range_bb)},
            {2, PlayerHandEntry(range_utg)},
        };
        game_info.serialize(game_information_dir, opts.force);
        cout << "Wrote game information at " << game_information_dir << endl;
    }

    shared_ptr<ActionIdAsChipsMapper> mapper = 
        make_shared<ActionIdAsChipsMapper>(*game_info.betting_rules);

    cout << "Loading cards cluster map from " << game_info.cluster_maps_path << "\n";
    auto cluster_map_t0 = chrono::steady_clock::now();
    shared_ptr<CardsClusterMap> cluster_map = 
        make_shared<CardsClusterMap>(
            CardsClusterMap::readCardsClusterMap(game_info.cluster_maps_path)
        );
    auto cluster_map_t1 = chrono::steady_clock::now();
    double cluster_map_sec = chrono::duration<double>(cluster_map_t1 - cluster_map_t0).count();
    cout << "Cards cluster map loaded in ";
    cout << log_utils::formatDouble(cluster_map_sec, 3) << " s" << endl;

    cout << "Initializing equity data" << endl;
    auto equity_init_t0 = chrono::steady_clock::now();
    if (opts.equity_data_dir) {
        EquityCalc::initializeDataFolder(
            filesystem::path(*opts.equity_data_dir),
            opts.no_turn_eq
        );
    } else {
        EquityCalc::initialize(nullopt, nullopt, nullopt);
    }
    auto equity_init_t1 = chrono::steady_clock::now();
    double equity_init_sec = chrono::duration<double>(equity_init_t1 - equity_init_t0).count();
    cout << "Equity initialization in ";
    cout << log_utils::formatDouble(equity_init_sec, 3) << " s" << endl;

    shared_ptr<HollowActionNode> hollow_root;
    // if continue run, try to load the hollow root from the checkpoint
    if (opts.continue_run) {
        filesystem::path checkpoint_hollow = tree_dir / kTreeFileName;
        GameTreeData tree_data = SerializationUtils::readTreeFromFile(
            checkpoint_hollow.string(),
            nullptr,  // use nullptr for data stores, we are getting rid of them in the 
            nullptr   // parallel mccfr 
        );

        if (tree_data.root != nullptr) {
            hollow_root = dynamic_pointer_cast<HollowActionNode>(tree_data.root);
            if (!hollow_root) {
                throw runtime_error(
                    "hollow_mccfr_track_postflop: checkpoint hollow tree "
                    "is not an action node"
                );
            }
            cout << "Loaded hollow tree from " << checkpoint_hollow << endl;
        } else {
            cout << "No hollow tree found in checkpoint, building new one" << endl;
        }
    }

    double starting_stack_bb_d = game_info_utils::getStartingStackBb(game_info);
    int starting_stack_bb = int(starting_stack_bb_d);
    if (double(starting_stack_bb) != starting_stack_bb_d) {
        throw runtime_error(
            "hollow_mccfr_track_postflop: "
            "starting_stack_bb is not an integer"
        );
    }

    if (!hollow_root) {
        cout << "Building hollow tree" << endl;
        auto tree_build_t0 = chrono::steady_clock::now();
        vector<Hand> hands(n_players, EMPTY_HAND);  // no fixed hands
        shared_ptr<const RoundNode> flop_root =
            RoundNode::applyInitialActions(
                starting_stack_bb,
                n_players,
                mapper,
                hands,
                game_info.voluntary_action_history[PREFLOP],
                flop_cards
            );
        HollowTreeBuilder builder;
        hollow_root = builder.build(
            flop_root,
            nullptr,  // use nullptr for data stores, we are getting rid of them in the 
            nullptr   // parallel mccfr 
        );
        auto tree_build_t1 = chrono::steady_clock::now();
        double tree_build_sec = chrono::duration<double>(tree_build_t1 - tree_build_t0).count();
        cout << "Hollow tree built in ";
        cout << log_utils::formatDouble(tree_build_sec, 3) << " s" << endl;
    }

    if (!opts.continue_run) {
        uint64_t num_nodes = SerializationUtils::writeTreeToFile(
            (tree_dir / kTreeFileName).string(),
            GameHeader(
                n_players,
                starting_stack_bb,
                *game_info.betting_rules
            ),
            opts.full_tree ? hollow_root : nullptr
        );
        cout << "Wrote hollow game tree (" << num_nodes << " nodes) ";
        cout << "to " << (tree_dir / kTreeFileName) << endl;
    }

    cout << "Hollow MCCFR (postflop root) — ";
    cout << log_utils::formatDouble(starting_stack_bb, 3) << "bb" << endl;
    cout << opts.n_iterations << " new card deals";
    if (opts.continue_run) {
        cout << " starting from iteration " << latest_snapshot_idx;
    }
    cout << endl;

    cout << "output directory: " << output_dir_path << endl;
    if (opts.save_every > 0) {
        cout << "save every " << opts.save_every << " card deals" << endl;
    } else {
        cout << "save only at the last card deal" << endl;
    }

    cout << endl;

    vector<optional<HandRange>> deal_ranges(n_players, nullopt);
    for (int i = 0; i < n_players; ++i) {
        if (game_info.hand_data.contains(i)) {
            deal_ranges[i] = get<HandRange>(game_info.hand_data[i]);
        }
    }

    const vector<uint8_t> flop_vec{flop_cards[0], flop_cards[1], flop_cards[2]};
    auto canon_cache = precomputeCanonCache(deal_ranges, flop_vec);
    auto equity_cache = precomputeEquityCache(deal_ranges, flop_vec);

    const uint64_t master_seed = opts.seed.value_or(random_device{}());
    cout << "Master seed: " << master_seed << endl;
    cout << "Samples per worker per sync: " << opts.samples_per_sync << endl;
    cout << "Merge groups: " << opts.merge_groups << endl;
    
    string sep_line = string(112, '-');
    cout << sep_line << endl;
    cout << setw(10) << "Card deals"
         << setw(12) << "Infosets"
         << setw(12) << "Actions"
         << setw(14) << "PosR+/IS"
         << setw(12) << "Max(R)"
         << setw(12) << "Min(R)"
         << setw(12) << "Time"
         << setw(12) << "dT(s)"
         << endl;
    cout << sep_line << endl;

    shared_ptr<const ICardsClusterKeyMap> cluster_keys =
        make_shared<CardsClusterKeyDirectCache>(*cluster_map, *canon_cache);
    // all cluster data we need is now in direct_cache
    canon_cache.reset();
    cluster_map.reset();

    auto [key_registry, cards_registry] = getKeyRegistries(
        opts.continue_run,
        key_registries_dir,
        *hollow_root,
        deal_ranges,
        std::move(cluster_keys),
        flop_vec
    );

    auto bucketed_cfr_store = loaded_regret_data.has_value()
        ? make_shared<BucketedCFRData>(
            BucketedCFRData::importFlatRegretMap(
                std::move(*loaded_regret_data), key_registry, *cards_registry
            )
        )
        : make_shared<BucketedCFRData>(key_registry, *cards_registry);

    ParallelHollowMCCFR parallel_mccfr(
        hollow_root,
        bucketed_cfr_store,
        deal_ranges,
        flop_vec,
        cards_registry,
        equity_cache,
        master_seed,
        opts.merge_groups
    );

    size_t n_runs_per_step = 
        opts.save_every > 0 ? opts.save_every : opts.n_iterations;

    size_t run_count = 0;
    size_t n_steps = opts.n_iterations / n_runs_per_step;
    if (opts.n_iterations % n_runs_per_step != 0) { n_steps++; }

    auto main_loop_t0 = chrono::steady_clock::now();
    auto last_log_t = main_loop_t0;
    double training_run_only_sec = 0.0;

    for (size_t step_idx = 0; step_idx < n_steps; ++step_idx) {
        
        size_t n_runs_this_step = min(n_runs_per_step, opts.n_iterations - run_count);
        
        const auto run_t0 = chrono::steady_clock::now();

        // ====================================================================
        // main training call
        // ====================================================================
        parallel_mccfr.run(n_runs_this_step, opts.samples_per_sync, opts.mp);
        
        const auto run_t1 = chrono::steady_clock::now();
        training_run_only_sec += chrono::duration<double>(run_t1 - run_t0).count();
        
        run_count += n_runs_this_step;

        size_t global_run_count = latest_snapshot_idx + run_count;

        saveRegretData(
            strategy_dir,
            global_run_count,
            bucketed_cfr_store->buildFlatRegretMap(key_registry, *cards_registry)
        );
    
        auto now = chrono::steady_clock::now();
        double total_sec = chrono::duration<double>(now - main_loop_t0).count();
        double dt_sec = chrono::duration<double>(now - last_log_t).count();
        last_log_t = now;

        int total_m = int(total_sec) / 60;
        int total_s = int(total_sec) % 60;
        ostringstream time_oss;
        time_oss << total_m << ':' << setfill('0') << setw(2) << total_s;

        RegretMetrics m = getRegretMetrics(*bucketed_cfr_store);
        cout << setw(10) << log_utils::formatLongInt(global_run_count)
                << setw(12) << m.num_infosets
                << setw(12) << m.total_actions
                << setw(14) << fixed << setprecision(2) << m.avg_positive_regret
                << setw(12) << fixed << setprecision(2) << m.max_regret
                << setw(12) << fixed << setprecision(2) << m.min_regret
                << setw(12) << time_oss.str()
                << setw(12) << fixed << setprecision(3) << dt_sec
                << "\n";
    }

    const auto main_loop_t1 = chrono::steady_clock::now();
    double main_loop_sec = chrono::duration<double>(main_loop_t1 - main_loop_t0).count();

    cout << sep_line << endl;
    {
        RegretMetrics final_m = getRegretMetrics(*bucketed_cfr_store);
        cout << "Infoset slots allocated: " << final_m.num_slots
             << ", visited: " << final_m.num_infosets << endl;
    }
    cout << "Main loop in ";
    cout << log_utils::formatDouble(main_loop_sec, 3) << " s" << endl;
    cout << "Training (ParallelHollowMCCFR::run only) in ";
    cout << log_utils::formatDouble(training_run_only_sec, 3) << " s" << endl;

    const ParallelHollowMCCFR::Stats& train_stats = parallel_mccfr.stats();
    size_t target_traversals = parallel_mccfr.targetTraversalsExecuted();
    cout << "  run wall time: ";
    cout << log_utils::formatDouble(train_stats.run_wall_time_s, 3) << " s" << endl;
    cout << "  traversal phase wall time: ";
    cout << log_utils::formatDouble(train_stats.traversal_phase_wall_time_s, 3) << " s" << endl;
    cout << "  reduction wall in ";
    cout << log_utils::formatDouble(train_stats.reduction_wall_time_s, 3) << " s" << endl;
    if (train_stats.run_wall_time_s > 0.0) {
        cout << "  target traversals per second ";
        cout << log_utils::formatDouble(
            double(target_traversals) / train_stats.run_wall_time_s,
            0
        ) << endl;
    }

    double phase_total_s = train_stats.traversal_phase_wall_time_s
        + train_stats.reduction_wall_time_s;
    if (phase_total_s > 0.0) {
        cout << "  reduction share ";
        cout << log_utils::formatDouble(
            100.0 * train_stats.reduction_wall_time_s / phase_total_s, 1
        ) << "%" << endl;
    }

    if (training_run_only_sec > 0.0) {
        cout << "  run() phase sum (traversal+reduction) ";
        cout << log_utils::formatDouble(phase_total_s, 3) << " s" << endl;
    }

    size_t n_threads = train_stats.n_run_threads > 0
        ? train_stats.n_run_threads
        : (opts.mp ? omp_get_max_threads() : 1);
    if (train_stats.traversal_busy_time_s > 0.0
        && train_stats.traversal_phase_wall_time_s > 0.0
        && n_threads > 0) {
        cout << "  worker busy sum in ";
        cout << log_utils::formatDouble(train_stats.traversal_busy_time_s, 3) << " s" << endl;
        double aggregate_idle_wait_s =
            n_threads * train_stats.traversal_phase_wall_time_s
            - train_stats.traversal_busy_time_s;
        cout << "  aggregate idle/wait in traversal phase ";
        cout << log_utils::formatDouble(max(0.0, aggregate_idle_wait_s), 3) << " s" << endl;
        // split of the idle: waiting for the slowest worker of the cycle
        // vs barrier and wake-up overhead after every worker has finished
        double imbalance_s = train_stats.traversal_wait_slowest_time_s;
        double barrier_overhead_s = max(0.0, aggregate_idle_wait_s - imbalance_s);
        cout << "    of which worker imbalance ";
        cout << log_utils::formatDouble(imbalance_s, 3) << " s, barrier/wake overhead ";
        cout << log_utils::formatDouble(barrier_overhead_s, 3) << " s" << endl;
        cout << "  parallel efficiency ";
        cout << log_utils::formatDouble(
            100.0 * train_stats.traversal_busy_time_s
                / (train_stats.traversal_phase_wall_time_s * n_threads),
            1
        ) << "%" << endl;
        cout << "  busy time by thread:";
        for (double busy_s : train_stats.traversal_busy_time_by_thread_s) {
            cout << " " << log_utils::formatDouble(busy_s, 3);
        }
        cout << " s" << endl;
    }

    if (train_stats.cycles > 0) {
        cout << "Synchronization cycles: "
             << log_utils::formatLongInt(train_stats.cycles) << endl;
        cout << "Average deals per cycle: "
             << log_utils::formatDouble(
                 double(train_stats.deals_executed) / double(train_stats.cycles), 2
             ) << endl;
        if (train_stats.deals_executed > 0) {
            cout << "Average records per deal: "
                 << log_utils::formatDouble(
                     double(train_stats.records_accumulated)
                         / double(train_stats.deals_executed),
                     1
                 ) << endl;
        }
    }

    if (!train_stats.worker_record_pool_stats.empty()) {
        size_t peak_records = 0;
        size_t peak_capacity = 0;
        size_t growth_events = 0;
        for (const UpdateRecordPoolStats& worker_stats :
             train_stats.worker_record_pool_stats) {
            peak_records = max(peak_records, worker_stats.peak_record_count);
            peak_capacity = max(peak_capacity, worker_stats.peak_record_capacity);
            growth_events += worker_stats.growth_events;
        }
        cout << "Peak worker records per sync batch: "
             << log_utils::formatLongInt(peak_records) << endl;
        cout << "Peak worker record capacity: "
             << log_utils::formatLongInt(peak_capacity) << endl;
        cout << "Worker record-pool growth events: "
             << log_utils::formatLongInt(growth_events) << endl;
    }

    cout << "Deal samples executed: "
         << log_utils::formatLongInt(train_stats.deals_executed)
         << endl;
    cout << "Target traversals executed: "
         << log_utils::formatLongInt(target_traversals)
         << endl;

    if (opts.metrics_json) {
        ParallelMCCFRRunInfo{
            .main_loop_s = main_loop_sec,
            .training_run_only_s = training_run_only_sec,
            .target_traversals_executed = target_traversals,
            .deals_requested = size_t(opts.n_iterations),
            .threads_requested = size_t(opts.mp ? omp_get_max_threads() : 1),
            .mp = opts.mp,
            .samples_per_sync = opts.samples_per_sync,
            .merge_groups = opts.merge_groups,
            .seed = opts.seed,
            .equity_data_dir = opts.equity_data_dir,
            .stats = train_stats,
        }.toJson(output_dir_path);
    }

    cout << "Done.\n";
    return 0;
}
