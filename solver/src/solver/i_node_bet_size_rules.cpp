#include "abstract/nodes/monte_carlo_wrap.h"
#include "solver/i_note_bet_size_rules.h"
#include "solver/round_node.h"
#include "traversal/bfs_iterator.h"
#include <set>
#include <iostream>


bool CheckDuplicateActions::noDuplicateActions(
    double starting_stack, int n_players,
    shared_ptr<IBetActionMapper> bet_size_rules
) {
    auto root = make_shared<PokerRoundNode>(
        starting_stack, n_players, bet_size_rules
    );
    auto mc_root = make_shared<MonteCarloWrap<PokerRoundNode>>(root);
    BFSIterator<MonteCarloWrap<PokerRoundNode>> iterator(mc_root);

    while (iterator.hasNext()) {

        auto node = iterator.next();
        auto legal_actions = node->getLegalActions();
        set<int> unique_actions(legal_actions.begin(), legal_actions.end());
        if (unique_actions.size() != legal_actions.size()) {
            return false;
        }
        if (node->getWrappedNode()->getActionType() == PokerRoundNode::ActionType::MAKE_BET) {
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