#include "abstract/nodes/monte_carlo_wrap.h"
#include "solver/game_node/i_note_bet_size_rules.h"
#include "solver/game_node/action_id_as_chips_rules.h"
#include "solver/game_node/round_node.h"
#include "traversal/bfs_iterator.h"
#include <set>
#include <iostream>


bool CheckDuplicateActions::noDuplicateActions(
    double starting_stack, int n_players,
    shared_ptr<ActionIdAsChipsMapper> bet_size_rules
) {
    auto root = make_shared<RoundNode>(
        starting_stack, n_players, bet_size_rules
    );
    auto mc_root = make_shared<MonteCarloWrap<RoundNode>>(root);
    BFSIterator<MonteCarloWrap<RoundNode>> iterator(mc_root);

    while (iterator.hasNext()) {

        auto node = iterator.next();
        auto legal_actions = node->getLegalActions();
        set<int> unique_actions(legal_actions.begin(), legal_actions.end());
        if (unique_actions.size() != legal_actions.size()) {
            return false;
        }
        if (node->getWrappedNode()->getActionType() == RoundNode::ActionType::MAKE_BET) {
            vector<int> bet_sizes;
            for (int action : legal_actions) {
                bet_sizes.push_back(node->getWrappedNode()->getActionBetSize(action));
            }
            set<int> unique_bet_sizes(bet_sizes.begin(), bet_sizes.end());
            if (unique_bet_sizes.size() != bet_sizes.size()) {
                return false;
            }
        }
    }
    return true;
}