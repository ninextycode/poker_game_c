#include "solver/exec/bet_rules.h"
#include "solver/exec/postflop_deal_ranges.h"
#include "solver/game_node/action_id_as_chips_rules.h"
#include "solver/mccfr/hollow_mccfr.h"
#include "solver/misc_utils/log_utils.h"
#include "solver/misc_utils/regret_snapshot_paths.h"
#include "solver/serialization/serialization_utils.h"
#include "solver/hollow_node/hollow_tree_builder.h"
#include "solver/straregy_key/cards_cluster_map.h"
#include "solver/straregy_key/cluster_cards_key_factory.h"
#include "solver/game_node/round_node.h"
#include "solver/round_cards/card_sampler.h"
#include "solver/round_cards/equity_calc.h"
#include "solver/round_cards/hand_range.h"
#include "solver/round_cards/round_cards.h"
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
#include <sstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

using namespace std;

namespace {

/// Layout under `-o/--output-dir` (output root): tree, regret snapshots, portable game bundle.
constexpr const char* kTreeSubdir = "tree";
constexpr const char* kStrategySubdir = "strategy";
constexpr const char* kGameInformationSubdir = "game_information";
constexpr const char* kTreeFileName = "game_tree_postflop.bin";

struct RegretMetrics {
    size_t num_infosets = 0;
    double avg_positive_regret = 0.0;
    double max_regret = 0.0;
    double min_regret = 0.0;
    int total_actions = 0;
};

struct CliOpts {
    int n_iterations = 100000;
    int log_every = 1000;
    optional<int> save_every;

    optional<string> equity_data_dir;

    string output_dir;
    bool force = false;

    bool continue_run = false;
    // initial parameters (must not be passed with --continue)
    optional<string> clusters_dir;
    optional<vector<string>> flop;
    optional<double> starting_stack_bb;
    bool full_tree = false;

    bool is_help = false;
};

RegretMetrics getRegretMetrics(const StrategyRegretMap<HollowMCCFR::SKey>& regret_data) {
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
            throw runtime_error("hollow_mccfr_track_postflop: output directory is not empty");
        }

        if (force) {
            filesystem::remove_all(out_path);
            cout << "Removed output directory (--force)" << endl;
        }
    }

    filesystem::create_directories(out_path);
}

uint64_t generateIterationSeed(uint32_t base_seed, uint32_t global_iter) {
    seed_seq seq{base_seed, global_iter};
    array<uint32_t, 2> state_data = {0, 0};
    seq.generate(state_data.begin(), state_data.end());
    return uint64_t(state_data[0]) | (uint64_t(state_data[1]) << 32);
}

void saveRegretData(
    const filesystem::path& output_dir, int iter,
    const StrategyRegretMap<HollowMCCFR::SKey>& regret_data
) {
    string name = regret_snapshot::regretDataFileName(iter);
    const filesystem::path path = output_dir / name;
    ofstream out(path, ios::binary);
    SerializationUtils::serializeStrategyRegretMap(regret_data, out);
}

void parsePostflopCli(int argc, char** argv, CliOpts& opts) {
    CLI::App app{
        "Hollow MCCFR — postflop root: fixed flop (CLI), weighted hole sampling, same regret loop as "
        "hollow_mccfr_track"
    };
    app.add_option("-n,--iterations", opts.n_iterations, "New training iterations to run")
        ->default_val(100000)
        ->check(CLI::PositiveNumber);
    app.add_option(
        "-o,--output-dir",
        opts.output_dir,
        "Output root: subfolders \"tree\" (game tree .bin), \"strategy\" (regret snapshots), "
        "\"game_information\" (game_info.json + range bins). Same empty-dir / --force rules as hollow_mccfr_track."
    )
        ->required();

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
        "Write snapshot every N iterations, zero to save only the last iteration"
    )
        ->check(CLI::NonNegativeNumber);

    app.add_option(
        "-l,--log-every",
        opts.log_every,
        "Print metrics table every N iterations (default: 1000)"
    )
        ->default_val(1000)
        ->check(CLI::PositiveNumber);

    try {
        app.parse(argc, argv);
    } catch (const CLI::CallForHelp& e) {
        opts.is_help = true;
        app.exit(e);
    } catch (const CLI::ParseError& e) {
        throw runtime_error("hollow_mccfr_track_postflop: CLI parse error");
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
            || opts.equity_data_dir.has_value()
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

    int save_every = opts.save_every.value_or(opts.log_every);

    filesystem::path output_dir_path = filesystem::path(opts.output_dir);
    filesystem::path tree_dir = output_dir_path / kTreeSubdir;
    filesystem::path strategy_dir = output_dir_path / kStrategySubdir;
    filesystem::path game_information_dir = output_dir_path / kGameInformationSubdir;

    auto cfr_store = make_shared<CFRData<HollowMCCFR::SKey>>();
    int latest_iter = 0;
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
        latest_iter = snapshots.back().second;
        
        ifstream regret_in(latest_snapshot_path, ios::binary);
        cfr_store->regret_data_ =
            SerializationUtils::deserializeStrategyRegretMap<HollowMCCFR::SKey>(regret_in);

        cout << "Loaded regret checkpoint " << latest_snapshot_path;
        cout << " (" << cfr_store->regret_data_.size() << " infosets);";
        cout << " iteration continues from " << latest_iter << endl;
    } else {
        flop_cards = parseFlopCards(*opts.flop);

        // init output directories
        initOutputRoot(output_dir_path, opts.force);
        for (auto& d : {tree_dir, strategy_dir, game_information_dir}) {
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

        game_info.cluster_maps_path = clusters_path;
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
        make_shared<ActionIdAsChipsMapper>(game_info.betting_rules);

    cout << "Loading cards cluster map from " << game_info.cluster_maps_path << "\n";
    auto cluster_map_t0 = chrono::steady_clock::now();
    shared_ptr<CardsClusterMap> cluster_mapper = 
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
        EquityCalc::initializeDataFolder(filesystem::path(*opts.equity_data_dir));
    } else {
        EquityCalc::initialize(nullopt, nullopt, nullopt);
    }
    auto equity_init_t1 = chrono::steady_clock::now();
    double equity_init_sec = chrono::duration<double>(equity_init_t1 - equity_init_t0).count();
    cout << "Equity initialization in ";
    cout << log_utils::formatDouble(equity_init_sec, 3) << " s" << endl;

    shared_ptr<PlayerEquityStore> player_equity_store =
        make_shared<PlayerEquityStore>(Stage::FLOP, Stage::SHOWDOWN);
    shared_ptr<ClusterCardsKeyStore> cards_key_store = 
        make_shared<ClusterCardsKeyStore>(
            make_shared<ClusterCardsKeyFactory>(cluster_mapper)
        );

    shared_ptr<HollowActionNode> hollow_root;
    // if continue run, try to load the hollow root from the checkpoint
    if (opts.continue_run) {
        filesystem::path checkpoint_hollow = tree_dir / kTreeFileName;
        GameTreeData tree_data = SerializationUtils::readTreeFromFile(
            checkpoint_hollow.string(),
            cards_key_store,
            player_equity_store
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
            cards_key_store,
            player_equity_store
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

    HollowMCCFR mccfr(hollow_root, n_players, cfr_store);

    cout << "Hollow MCCFR (postflop root) — ";
    cout << log_utils::formatDouble(starting_stack_bb, 3) << "bb" << endl;
    cout << opts.n_iterations << " new iterations";
    if (opts.continue_run) {
        cout << " starting from iteration " << latest_iter;
    }
    cout << endl;

    cout << "output directory: " << output_dir_path << endl;
    cout << "save every " << save_every << " iterations" << endl;
    cout << "log every " << opts.log_every << " iterations" << endl;

    cout << endl;

    string sep_line = string(112, '-');
    cout << sep_line << endl;
    cout << setw(10) << "Iter"
         << setw(12) << "Infosets"
         << setw(12) << "Actions"
         << setw(14) << "Avg(R+)"
         << setw(12) << "Max(R)"
         << setw(12) << "Min(R)"
         << setw(12) << "Time"
         << setw(12) << "dT(s)"
         << endl;
    cout << sep_line << endl;

    vector<int> dead_players;
    for (int i = 0; i < n_players; ++i) {
        if (!game_info.hand_data.contains(i)) {
            dead_players.push_back(i);
        }
    }
    RoundCards round_cards(n_players, dead_players);
    uint32_t k_round_cards_seed = 42;

    vector<optional<HandRange>> deal_ranges(n_players, nullopt);
    for (int i = 0; i < n_players; ++i) {
        if (game_info.hand_data.contains(i)) {
            deal_ranges[i] = get<HandRange>(game_info.hand_data[i]);
        }
    }
    CardSampler deal_sampler(deal_ranges, k_round_cards_seed);
    deal_sampler.freezeFlop(flop_cards);

    const auto iter_t0 = chrono::steady_clock::now();
    auto last_log_t = iter_t0;

    chrono::duration<double, milli> phase_equity_ms{};
    chrono::duration<double, milli> phase_keys_ms{};
    chrono::duration<double, milli> phase_cfr_ms{};

    struct IterPhaseMs {
        double equity = 0.0;
        double keys = 0.0;
        double cfr = 0.0;
    };
    vector<IterPhaseMs> iter_phase_ms;
    iter_phase_ms.reserve(opts.n_iterations);

    for (int i = 0; i < opts.n_iterations; ++i) {
        uint32_t global_iter = latest_iter + i;
        // re-seeding makes iteration deal a function of (base_seed, global_iter) only
        uint64_t iteration_seed = generateIterationSeed(k_round_cards_seed, global_iter);
        deal_sampler.seed(iteration_seed);
        
        vector<Hand> sampled_hands;
        vector<uint8_t> community;
        deal_sampler.sampleCards(sampled_hands, community);
        round_cards.updateCards(sampled_hands, community);

        double iter_equity_ms = 0.0;
        double iter_keys_ms = 0.0;
        double iter_cfr_ms = 0.0;
        {
            const auto t0 = chrono::high_resolution_clock::now();
            player_equity_store->updateCards(round_cards);
            iter_equity_ms = chrono::duration<double, milli>(
                chrono::high_resolution_clock::now() - t0).count();
            phase_equity_ms += chrono::duration<double, milli>(iter_equity_ms);
        }
        {
            const auto t0 = chrono::high_resolution_clock::now();
            cards_key_store->updateCards(round_cards);
            iter_keys_ms = chrono::duration<double, milli>(
                chrono::high_resolution_clock::now() - t0).count();
            phase_keys_ms += chrono::duration<double, milli>(iter_keys_ms);
        }
        {
            const auto t0 = chrono::high_resolution_clock::now();
            mccfr.run();
            iter_cfr_ms = chrono::duration<double, milli>(
                chrono::high_resolution_clock::now() - t0).count();
            phase_cfr_ms += chrono::duration<double, milli>(iter_cfr_ms);
        }

        iter_phase_ms.push_back({iter_equity_ms, iter_keys_ms, iter_cfr_ms});

        bool is_first_iter = i == 0;
        bool is_last_iter = i == (opts.n_iterations - 1);
        size_t n_iterations_passed = global_iter + 1;
        if (is_last_iter || (
            save_every > 0
            && n_iterations_passed % save_every == 0
        )) {
            saveRegretData(strategy_dir, n_iterations_passed, cfr_store->regret_data_);
        }

        bool must_log = is_first_iter || is_last_iter;

        if (must_log || (opts.log_every > 0 && n_iterations_passed % opts.log_every == 0)) {
            auto now = chrono::steady_clock::now();
            double total_sec = chrono::duration<double>(now - iter_t0).count();
            double dt_sec = chrono::duration<double>(now - last_log_t).count();
            last_log_t = now;

            int total_m = static_cast<int>(total_sec) / 60;
            int total_s = static_cast<int>(total_sec) % 60;
            ostringstream time_oss;
            time_oss << total_m << ':' << setfill('0') << setw(2) << total_s;

            RegretMetrics m = getRegretMetrics(cfr_store->regret_data_);
            cout << setw(10) << n_iterations_passed
                 << setw(12) << m.num_infosets
                 << setw(12) << m.total_actions
                 << setw(14) << fixed << setprecision(2) << m.avg_positive_regret
                 << setw(12) << fixed << setprecision(2) << m.max_regret
                 << setw(12) << fixed << setprecision(2) << m.min_regret
                 << setw(12) << time_oss.str()
                 << setw(12) << fixed << setprecision(3) << dt_sec
                 << "\n";
        }
    }

    cout << sep_line << endl;

    const auto mean_last_ms = [](
        const vector<IterPhaseMs>& d,
        size_t window,
        double IterPhaseMs::* field
    ) -> double {
        if (d.empty()) { return 0.0; }
        const size_t n = min(window, d.size());
        double sum = 0.0;
        for (size_t j = d.size() - n; j < d.size(); ++j) {
            sum += d[j].*field;
        }
        return sum / double(n);
    };

    double eq_all = phase_equity_ms.count() / double(opts.n_iterations);
    double keys_all = phase_keys_ms.count() / double(opts.n_iterations);
    double cfr_all = phase_cfr_ms.count() / double(opts.n_iterations);
    double eq_10k = mean_last_ms(iter_phase_ms, 10000, &IterPhaseMs::equity);
    double keys_10k = mean_last_ms(iter_phase_ms, 10000, &IterPhaseMs::keys);
    double cfr_10k = mean_last_ms(iter_phase_ms, 10000, &IterPhaseMs::cfr);
    double eq_1k = mean_last_ms(iter_phase_ms, 1000, &IterPhaseMs::equity);
    double keys_1k = mean_last_ms(iter_phase_ms, 1000, &IterPhaseMs::keys);
    double cfr_1k = mean_last_ms(iter_phase_ms, 1000, &IterPhaseMs::cfr);
    
    cout << "Phase timing (mean ms/iter):\n"
         << fixed << setprecision(4)
         << "  All " << opts.n_iterations << " iters — PlayerEquityStore::updateCards: " << eq_all
         << " ms, ClusterCardsKeyStore::updateCards: " << keys_all
         << " ms, HollowMCCFR::run: " << cfr_all << " ms\n"
         << "  Last 10k iters — PlayerEquityStore::updateCards: " << eq_10k
         << " ms, ClusterCardsKeyStore::updateCards: " << keys_10k
         << " ms, HollowMCCFR::run: " << cfr_10k << " ms\n"
         << "  Last 1k iters — PlayerEquityStore::updateCards: " << eq_1k
         << " ms, ClusterCardsKeyStore::updateCards: " << keys_1k
         << " ms, HollowMCCFR::run: " << cfr_1k << " ms\n";
    cout << "Done.\n";
    return 0;
}
