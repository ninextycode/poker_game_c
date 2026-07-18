#include "solver/game_node/action_id_as_chips_rules.h"
#include "solver/mccfr/hollow_mccfr.h"
#include "solver/serialization/serialization_utils.h"
#include "solver/hollow_node/hollow_tree_builder.h"
#include "solver/straregy_key/cards_cluster_map.h"
#include "solver/straregy_key/cluster_cards_key_factory.h"
#include "solver/game_node/round_node.h"
#include "solver/round_cards/card_sampler.h"
#include "solver/round_cards/equity_calc.h"
#include "solver/round_cards/round_cards.h"

#include <CLI/CLI.hpp>

#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <memory>
#include <optional>
#include <sstream>
#include <system_error>
#include <vector>

using namespace std;

namespace {

struct RegretMetrics {
    size_t num_infosets = 0;
    double avg_positive_regret = 0.0;
    double max_regret = 0.0;
    double min_regret = 0.0;
    int total_actions = 0;
};

RegretMetrics calculateRegretMetrics(
    const StrategyRegretMap<HollowMCCFR::SKey>& regret_data
) {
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

/** Same betting / abstraction rules as hollow_tree_build / hollow_tree_serialization. */
ActionIdAsChipsMapper::BetSizeRules makeHuPokerRules() {
    ActionIdAsChipsMapper::BetSizeRules rules;
    rules.preflop_bet_sizes_bb = {3.0};
    rules.flop_bet_sizes_p_pot = {0.33, 0.75};
    rules.turn_bet_sizes_p_pot = {0.66, 1.25};
    rules.river_bet_sizes_p_pot = {0.66, 1.25};

    rules.preflop_raise_size_p_bet = {3.0};
    rules.flop_raise_size_p_bet = {3.0};
    rules.turn_raise_size_p_bet = {3.0};
    rules.river_raise_size_p_bet = {3.0};

    rules.epsilon_merge_threshold = 0.05;
    rules.min_spr_for_allin = 0.4;
    rules.add_geometric_bet = true;
    rules.add_geometric_raise = false;
    rules.add_min_raise = false;

    rules.max_preflop_n_bet = 4;
    rules.max_flop_n_raise = 2;
    rules.max_turn_n_raise = 2;
    rules.max_river_n_raise = 2;

    return rules;
}

void saveRegretDataBin(
    const filesystem::path& output_dir,
    int iter,
    const StrategyRegretMap<HollowMCCFR::SKey>& regret_data
) {
    ostringstream name;
    name << "regret_data_" << setfill('0') << setw(8) << iter << ".bin";
    const filesystem::path path = output_dir / name.str();
    ofstream out(path, ios::binary);
    if (!out) {
        cerr << "Failed to open " << path << " for writing\n";
        exit(1);
    }
    SerializationUtils::serializeStrategyRegretMap(regret_data, out);
}

} // namespace

int main(int argc, char** argv) {
    constexpr double starting_stack_bb = 12.0;
    constexpr int n_players = 2;

    int n_iterations = 100000;
    int log_every = 1000;
    optional<int> save_every_opt;
    string output_dir;
    bool full_tree = false;

    CLI::App app{"Hollow MCCFR — heads-up training with regret metrics and optional checkpoints"};
    app.add_option("-n,--iterations", n_iterations, "Training iterations")
        ->default_val(100000)
        ->check(CLI::PositiveNumber);
    app.add_option("-l,--log-every", log_every, "Print metrics table every N iterations")
        ->default_val(1000)
        ->check(CLI::PositiveNumber);
    app.add_option(
        "-o,--output-dir",
        output_dir,
        "Directory for game_tree_<n>_players_<stack>bb.bin (game metadata; full node list only with --full-tree) "
        "and regret_data_<iter>.bin snapshots (8-digit iter). Created if missing; if it already "
        "exists it must be empty. If omitted, no files are written."
    );
    app.add_flag(
        "--full-tree",
        full_tree,
        "With --output-dir, serialize the entire hollow tree to game_tree_<n>_players_<stack>bb.bin. "
        "Default: header only (rules/stack/players, zero nodes), small and fast."
    );
    app.add_option(
        "-s,--save-every",
        save_every_opt,
        "Write a snapshot every N iterations (default: same as --log-every). Ignored if --output-dir is not set."
    )->check(CLI::PositiveNumber);

    CLI11_PARSE(app, argc, argv);

    const int save_every = save_every_opt.value_or(log_every);

    filesystem::path output_dir_path;
    if (!output_dir.empty()) {
        output_dir_path = filesystem::path(output_dir);
        error_code ec;
        if (filesystem::exists(output_dir_path, ec)) {
            if (ec) {
                cerr << "Failed to stat output path " << output_dir_path << ": "
                     << ec.message() << "\n";
                return 1;
            }
            if (!filesystem::is_directory(output_dir_path)) {
                cerr << "Output path exists and is not a directory: " << output_dir_path
                     << "\n";
                return 1;
            }
            const bool empty = filesystem::is_empty(output_dir_path, ec);
            if (ec) {
                cerr << "Cannot read output directory " << output_dir_path << ": "
                     << ec.message() << "\n";
                return 1;
            }
            if (!empty) {
                cerr << "Output directory is not empty (refusing to overwrite): "
                     << output_dir_path << "\n";
                return 1;
            }
        }
        const bool created =
            filesystem::create_directories(output_dir_path, ec);
        if (ec) {
            cerr << "Failed to create output directory " << output_dir_path << ": "
                 << ec.message() << "\n";
            return 1;
        }
        if (created) {
            cout << "Created output directory " << output_dir_path << "\n";
        } else {
            cout << "Output directory already exists (empty): " << output_dir_path << "\n";
        }
    }

    ActionIdAsChipsMapper::BetSizeRules bet_size_rules = makeHuPokerRules();

    shared_ptr<RoundNode> poker_root = make_shared<RoundNode>(
        starting_stack_bb,
        n_players,
        make_shared<ActionIdAsChipsMapper>(bet_size_rules)
    );

    string clusters_path = "/home/maxim/Programming/poker_bot/game_model_c/data/clusters/";
    cout << "Loading cards cluster map from " << clusters_path << "\n";
    const auto cluster_map_t0 = chrono::steady_clock::now();
    shared_ptr<const CardsClusterMap> cluster_mapper = make_shared<CardsClusterMap>(
        CardsClusterMap::readCardsClusterMap(filesystem::path(clusters_path))
    );
    const auto cluster_map_t1 = chrono::steady_clock::now();
    double cluster_map_sec = chrono::duration<double>(cluster_map_t1 - cluster_map_t0).count();
    cout << "Cards cluster map loaded in " << fixed << setprecision(3) << cluster_map_sec
         << " s\n";

    EquityCalc::initialize(
        nullopt,
        optional<filesystem::path>{filesystem::path("data/flop_equity")},
        nullopt
    );

    shared_ptr<PlayerEquityStore> player_equity_store = make_shared<PlayerEquityStore>();
    shared_ptr<ClusterCardsKeyStore> cards_key_store = make_shared<ClusterCardsKeyStore>(
        make_shared<ClusterCardsKeyFactory>(cluster_mapper)
    );

    HollowTreeBuilder builder;
    shared_ptr<HollowActionNode> hollow_root = builder.build(
        poker_root,
        cards_key_store,
        player_equity_store
    );

    if (!output_dir.empty()) {
        const string tree_filename = string("game_tree_") + to_string(n_players) + "_players_"
            + to_string(static_cast<int>(starting_stack_bb)) + "bb.bin";
        const filesystem::path tree_path = output_dir_path / tree_filename;
        try {
            shared_ptr<HollowRoundNode> tree_to_write = full_tree
                ? static_pointer_cast<HollowRoundNode>(hollow_root)
                : nullptr;
            const uint64_t num_nodes = SerializationUtils::writeTreeToFile(
                tree_path.string(),
                n_players,
                static_cast<int>(starting_stack_bb),
                bet_size_rules,
                tree_to_write
            );
            if (full_tree) {
                cout << "Wrote full hollow game tree (" << num_nodes << " nodes) to " << tree_path
                     << "\n";
            } else {
                cout << "Wrote hollow game tree header (0 nodes; use --full-tree for body) to "
                     << tree_path << "\n";
            }
        } catch (const exception& e) {
            cerr << "Failed to write hollow game tree: " << e.what() << "\n";
            return 1;
        }
    }

    auto cfr_store = make_shared<CFRData<HollowMCCFR::SKey>>();
    HollowMCCFR mccfr(hollow_root, n_players, cfr_store);

    cout << "Hollow MCCFR — heads-up " << static_cast<int>(starting_stack_bb)
         << "bb, " << n_iterations << " iterations, log every " << log_every;
    if (!output_dir.empty()) {
        cout << ", save every " << save_every << " → " << output_dir;
    }
    cout << "\n";
    constexpr int k_sep_width = 112;
    cout << string(k_sep_width, '-') << "\n";
    cout << setw(10) << "Iter"
         << setw(12) << "Infosets"
         << setw(12) << "Actions"
         << setw(14) << "Avg(R+)"
         << setw(12) << "Max(R)"
         << setw(12) << "Min(R)"
         << setw(12) << "Time"
         << setw(12) << "dT(s)"
         << "\n";
    cout << string(k_sep_width, '-') << "\n";

    RoundCards round_cards = RoundCards(n_players);
    uint64_t k_round_cards_seed = 1;
    CardSampler card_sampler(n_players, k_round_cards_seed);
    card_sampler.seed(k_round_cards_seed);

    const auto iter_t0 = chrono::steady_clock::now();
    auto last_log_t = iter_t0;

    for (int i = 1; i <= n_iterations; ++i) {
        vector<Hand> hands;
        vector<uint8_t> community_cards;
        card_sampler.sampleCards(hands, community_cards);
        round_cards.updateCards(hands, community_cards);
        player_equity_store->updateCards(round_cards);
        cards_key_store->updateCards(round_cards);

        mccfr.run();

        if (!output_dir.empty() && save_every > 0
            && (i % save_every == 0 || i == n_iterations)) {
            saveRegretDataBin(output_dir_path, i, cfr_store->regret_data_);
        }

        if (i % log_every == 0 || i == 1 || i == n_iterations) {
            const auto now = chrono::steady_clock::now();
            const double total_sec = chrono::duration<double>(now - iter_t0).count();
            const double dt_sec = chrono::duration<double>(now - last_log_t).count();
            last_log_t = now;

            const int total_m = static_cast<int>(total_sec) / 60;
            const int total_s = static_cast<int>(total_sec) % 60;
            ostringstream time_oss;
            time_oss << total_m << ':' << setfill('0') << setw(2) << total_s;

            RegretMetrics m = calculateRegretMetrics(cfr_store->regret_data_);
            cout << setw(10) << i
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

    cout << string(k_sep_width, '-') << "\n";
    cout << "Done.\n";
    return 0;
}
