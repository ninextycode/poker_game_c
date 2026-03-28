#include "solver/hollow_node/hollow_tree_builder.h"
#include "solver/hollow_node/hollow_round_node.h"
#include "solver/game_node/round_node.h"
#include "solver/game_node/action_id_as_chips_rules.h"
#include <iostream>
#include <iomanip>
#include <memory>
#include <chrono>

using namespace std;
using clk = chrono::steady_clock;

static double elapsed_sec(clk::time_point t0) {
    return chrono::duration<double>(clk::now() - t0).count();
}

static void log_progress(const TreeBuildProgress& progress) {
    cout << "[hollow-tree-build] visited=" << progress.round_nodes_visited
         << " terminals=" << progress.terminal_nodes_built
         << " decisions=" << progress.decision_nodes_built
         << " elapsed=" << fixed << setprecision(2)
         << elapsed_sec(progress.start_time) << "s"
         << endl;
}

static TreeBuildProgress countHollowTreeNodes(
    const shared_ptr<HollowRoundNode>& root
) {
    TreeBuildProgress progress;
    progress.start_time = clk::now();

    vector<shared_ptr<HollowRoundNode>> stack;
    stack.push_back(root);

    while (!stack.empty()) {
        auto node = stack.back();
        stack.pop_back();
        ++progress.round_nodes_visited;

        if (node->isTerminal()) {
            ++progress.terminal_nodes_built;
        } else {
            ++progress.decision_nodes_built;
            auto& children =
                static_pointer_cast<HollowActionNode>(node)->getChildren();
            for (auto& child : children) {
                stack.push_back(child);
            }
        }
    }

    return progress;
}

int main() {
    constexpr double starting_stack_bb = 50.0;
    constexpr int n_players = 6;

    ActionIdAsChipsMapper::BetSizeRules bet_size_rules;
    bet_size_rules.preflop_bet_sizes_bb = {3.0};
    bet_size_rules.flop_bet_sizes_p_pot  = {0.33, 0.75};
    bet_size_rules.turn_bet_sizes_p_pot  = {0.66, 1.25};
    bet_size_rules.river_bet_sizes_p_pot = {0.66, 1.25};

    bet_size_rules.preflop_raise_size_p_bet = {3.0};
    bet_size_rules.flop_raise_size_p_bet    = {3.0};
    bet_size_rules.turn_raise_size_p_bet    = {3.0};
    bet_size_rules.river_raise_size_p_bet   = {3.0};

    bet_size_rules.epsilon_merge_threshold = 0.05;
    bet_size_rules.min_spr_for_allin = 0.4;
    bet_size_rules.add_geometric_bet = true;
    bet_size_rules.add_geometric_raise = false;
    bet_size_rules.add_min_raise = false;

    bet_size_rules.max_preflop_n_bet = 4;
    bet_size_rules.max_flop_n_raise = 2;
    bet_size_rules.max_turn_n_raise = 2;
    bet_size_rules.max_river_n_raise = 2;

    shared_ptr<RoundNode> root_node = make_shared<RoundNode>(
        starting_stack_bb,
        n_players,
        make_shared<ActionIdAsChipsMapper>(bet_size_rules)
    );

    shared_ptr<ClusterCardsKeyStore> cards_key_store(nullptr);
    shared_ptr<PlayerEquityStore> player_equity_store(nullptr);

    string label = to_string(n_players) + "-max "
                 + to_string(static_cast<int>(starting_stack_bb)) + "bb";

    // --- Multi-threaded build ---
    /*
    {
        cout << "=== Multi-threaded build (" << label << ") ===\n";
        HollowTreeBuilderMP builder_mp;

        size_t frontier_size = 128;
        
        auto t0 = clk::now();
        auto hollow_root_mp = builder_mp.build(
            root_node,
            cards_key_store,
            player_equity_store,
            frontier_size
        );
        double elapsed = elapsed_sec(t0);

        auto tree_stats = countHollowTreeNodes(hollow_root_mp);

        cout << "terminals=" << tree_stats.terminal_nodes_built
             << " decisions=" << tree_stats.decision_nodes_built
             << " total=" << tree_stats.round_nodes_visited
             << " time=" << fixed << setprecision(2) << elapsed << "s"
             << endl;
    }
    */
    // --- Single-threaded build ---
    {
        cout << "=== Single-threaded build (" << label << ") ===\n";
        HollowTreeBuilder builder;

        auto t0 = clk::now();
        auto hollow_root = builder.build(
            root_node,
            cards_key_store,
            player_equity_store,
            log_progress,
            500000
        );
        double elapsed = elapsed_sec(t0);

        auto tree_stats = countHollowTreeNodes(hollow_root);

        cout << "terminals=" << tree_stats.terminal_nodes_built
             << " decisions=" << tree_stats.decision_nodes_built
             << " total=" << tree_stats.round_nodes_visited
             << " time=" << fixed << setprecision(2) << elapsed << "s"
             << endl;
    }

    cout << endl;

    return 0;
}
