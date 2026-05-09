#include <iostream>
#include "traversal/graph_traversal.h"
#include "solver/game_node/round_node.h"
#include "abstract/nodes/monte_carlo_wrap.h"
#include "solver/game_node/action_id_as_chips_rules.h"
using namespace std;


int main(int argc, char** argv) {
    ActionIdAsChipsMapper::BetSizeRules bet_size_rules;
    bet_size_rules.preflop_bet_sizes_bb = {2.0, 3.0};
    bet_size_rules.flop_bet_sizes_p_pot = {0.33, 0.66};
    bet_size_rules.turn_bet_sizes_p_pot = {0.33, 1.25};
    bet_size_rules.river_bet_sizes_p_pot = {0.33, 1.25};

    bet_size_rules.preflop_raise_size_p_bet = {2.5, 3.5};
    bet_size_rules.flop_raise_size_p_bet = {2.5, 3.5};
    bet_size_rules.turn_raise_size_p_bet = {2.5, 3.5};
    bet_size_rules.river_raise_size_p_bet = {2.5, 3.5};

    bet_size_rules.min_spr_for_allin = 0.66;
    bet_size_rules.add_geometric_bet = true;
    bet_size_rules.add_geometric_raise = true;
    bet_size_rules.add_min_raise = true;

    auto poker_root_node = make_shared<RoundNode>(
        100, 2, make_shared<ActionIdAsChipsMapper>(bet_size_rules)
    );
    auto mc_poker_root_node = make_shared<MonteCarloWrap<RoundNode>>(
        poker_root_node
    );

    int depth_limit = 15;
    GraphTraversal<MonteCarloWrap<RoundNode>> traversal(
        mc_poker_root_node, 
        depth_limit
    );
    cout << "n_nodes = " << traversal.getNodeCount() << endl;
    
    string out_filename = "mc_poker_graph.json";
    traversal.exportGraph(out_filename);
    cout << "Graph exported to " << out_filename << endl;

    return 0;
}
