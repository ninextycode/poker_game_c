#include "solver/hollow_node/hollow_tree_builder.h"
#include "solver/hollow_node/hollow_round_node.h"
#include "solver/mixed_cards_node/mixed_nodes_utils.h"
#include "round_view/round_view.h"

#include <stdexcept>
#include <vector>
#include <deque>
#include <chrono>

using namespace std;

shared_ptr<HollowRoundNode> HollowTreeBuilder::makeHollowTerminalNode(
    const RoundView& rv,
    shared_ptr<PlayerEquityStore> player_equity_store
) {
    const vector<int> active = rv.getPlayersNotFolded();
    const vector<Pot<double>>& pots_bb = rv.getPotsBB();
    const vector<double>& player_bets_bb = rv.getPlayerBetsBBTotal();

    if (active.size() == 1) {
        return make_shared<HollowTerminalNodeFold>(
            pots_bb, active[0], player_bets_bb
        );
    } else {
        return make_shared<HollowTerminalNodeShowdown>(
            rv.getCurrentStage(),
            pots_bb,
            player_bets_bb,
            std::move(player_equity_store)
        );
    }
}

void HollowTreeBuilder::reportProgressIfNeeded() {
    if (!progress_callback_) {
        return;
    }
    if (progress_callback_freq_ == 0) {
        return;
    }

    if (progress_.round_nodes_visited % progress_callback_freq_ != 0) {
        return;
    }

    progress_callback_(progress_);
}


shared_ptr<HollowActionNode> HollowTreeBuilder::build(
    shared_ptr<const RoundNode> root_node,
    shared_ptr<ClusterCardsKeyStore> cards_key_store,
    shared_ptr<PlayerEquityStore> player_equity_store,
    ProgressCallback progress_callback,
    std::uint64_t progress_callback_freq
) {
    if (!root_node) {
        throw invalid_argument("Root node cannot be null");
    }

    cards_key_store_ = std::move(cards_key_store);
    player_equity_store_ = std::move(player_equity_store);
    progress_callback_ = std::move(progress_callback);
    progress_callback_freq_ = progress_callback_freq == 0 ? 1 : progress_callback_freq;

    // reset progress for this build
    progress_ = TreeBuildProgress{};
    progress_.start_time = chrono::steady_clock::now();

    // Decision node whose HollowActionNode is not yet built. We keep it on
    // the stack while we iterate through its children one by one.
    struct PendingDecisionNode {
        shared_ptr<const RoundNode> decision_node;
        vector<int> legal_actions;
        size_t index_of_next_child_to_build;
        vector<shared_ptr<HollowRoundNode>> hollow_children_built;
    };

    vector<PendingDecisionNode> pending_decision_nodes;

    // Collapse any leading chance nodes before we start stacking decisions.
    while (root_node->getType() == GameNode::Type::Chance) {
        const vector<int>& actions = root_node->getLegalActions();
        root_node = root_node->applyActionLimitChances(actions.front());
        ++progress_.round_nodes_visited;
    }

    if (root_node->getType() != GameNode::Type::Decision) {
        throw logic_error(
            "Invalid root node type while building hollow tree: " +
            root_node->getTypeString()
        );
    }

    // Root decision node goes on the stack as an in-progress node.
    pending_decision_nodes.push_back(
        PendingDecisionNode{
            root_node,
            root_node->getLegalActions(),
            0,
            {}
        }
    );

    // Single loop: always look at the top in-progress decision and process its
    // next child. When all children are processed, build its HollowActionNode,
    // pop it, and treat that as a child result for its parent.
    while (!pending_decision_nodes.empty()) {
        PendingDecisionNode& stack_top = pending_decision_nodes.back();

        if (stack_top.index_of_next_child_to_build == stack_top.legal_actions.size()) {
            // All children built: create the HollowActionNode for this decision.
            const auto& rv = stack_top.decision_node->getRoundView();
            ++progress_.decision_nodes_built;

            shared_ptr<HollowActionNode> hollow_decision =
                make_shared<HollowActionNode>(
                    rv.getCurrentStage(),
                    rv.getCurrentPlayerIdx(),
                    rv.getVoluntaryActionHistory(),
                    cards_key_store_,
                    std::move(stack_top.legal_actions),
                    std::move(stack_top.hollow_children_built)
                );

            pending_decision_nodes.pop_back();

            if (pending_decision_nodes.empty()) {
                // This was the root decision node.
                validateHollowTree(*hollow_decision);
                return hollow_decision;
            } else {
                // Otherwise, this decision is a child of the new top.
                // This is how the child's completion is passed up to the parent.
                PendingDecisionNode& parent = pending_decision_nodes.back();
                parent.hollow_children_built.push_back(
                    std::move(hollow_decision)
                );
            }
        } else {
            // There is a child to process for this decision.
            int action =
                stack_top.legal_actions[stack_top.index_of_next_child_to_build];
            stack_top.index_of_next_child_to_build++;

            shared_ptr<const RoundNode> child =
                stack_top.decision_node->applyActionLimitChances(action);
            ++progress_.round_nodes_visited;

            // Skip through chance nodes under this action.
            while (child->getType() == GameNode::Type::Chance) {
                const vector<int>& actions = child->getLegalActions();
                child = child->applyActionLimitChances(actions.front());
                ++progress_.round_nodes_visited;
            }

            if (child->getType() == GameNode::Type::Terminal) {
                const auto& rv = child->getRoundView();
                ++progress_.terminal_nodes_built;

                stack_top.hollow_children_built.push_back(
                    makeHollowTerminalNode(rv, player_equity_store_)
                );
            } else if (child->getType() == GameNode::Type::Decision) {
                pending_decision_nodes.push_back(PendingDecisionNode{
                    child,
                    child->getLegalActions(),
                    0,
                    {}
                });
            } else {
                throw logic_error(
                    "Invalid node type while building hollow tree: " +
                    child->getTypeString()
                );
            }

            reportProgressIfNeeded();
        }
    }

    // Should be unreachable because we either return from the root decision
    // case or from the root terminal case above.
    throw logic_error("Failed to build hollow tree");
}


shared_ptr<HollowActionNode> HollowTreeBuilderMP::build(
    shared_ptr<const RoundNode> root_node,
    shared_ptr<ClusterCardsKeyStore> cards_key_store,
    shared_ptr<PlayerEquityStore> player_equity_store,
    size_t frontier_size
) {
    if (!root_node) {
        throw invalid_argument("Root node cannot be null");
    }

    auto cycle_through_chance = [](shared_ptr<const RoundNode> node) {
        while (node->getType() == GameNode::Type::Chance) {
            node = node->applyActionLimitChances(node->getLegalActions().front());
        }
        return node;
    };

    root_node = cycle_through_chance(root_node);

    if (root_node->getType() != GameNode::Type::Decision) {
        throw logic_error(
            "Invalid root node type while building hollow tree (MP): " +
            root_node->getTypeString()
        );
    }


    struct NodeData {
        shared_ptr<const RoundNode> round_node;
        shared_ptr<HollowActionNode> hollow_node;
    };

    shared_ptr<HollowActionNode> root_hollow_node = make_shared<HollowActionNode>(
        root_node->getRoundView().getCurrentStage(),
        root_node->getRoundView().getCurrentPlayerIdx(),
        root_node->getRoundView().getVoluntaryActionHistory(),
        cards_key_store
    );

    deque<NodeData> nodes_wo_children;
    nodes_wo_children.push_back({root_node, root_hollow_node});



    // --- Phase 1: BFS to build the upper skeleton ---
    // Expand decision nodes from the queue until the number of queued
    // (unexpanded) items reaches frontier_size.

    while (nodes_wo_children.size() < frontier_size) {
        auto node_data = nodes_wo_children.front();
        nodes_wo_children.pop_front();

        auto round_node = node_data.round_node;
        auto hollow_node = node_data.hollow_node;

        const vector<int>& actions = round_node->getLegalActions();
        vector<shared_ptr<HollowRoundNode>> hollow_children;

        for (int action : actions) {
            auto round_node_child = round_node->applyActionLimitChances(action);
            round_node_child = cycle_through_chance(round_node_child);
            shared_ptr<HollowRoundNode> hollow_child;

            if (round_node_child->getType() == GameNode::Type::Terminal) {
                hollow_child = HollowTreeBuilder::makeHollowTerminalNode(
                    round_node_child->getRoundView(),
                    player_equity_store
                );
            } else if (round_node_child->getType() == GameNode::Type::Decision) {
                shared_ptr<HollowActionNode> hollow_action_node_child = make_shared<HollowActionNode>(
                    round_node_child->getRoundView().getCurrentStage(),
                    round_node_child->getRoundView().getCurrentPlayerIdx(),
                    round_node_child->getRoundView().getVoluntaryActionHistory(),
                    cards_key_store
                );

                hollow_child = hollow_action_node_child;

                // add this node to the list of nodes without children
                nodes_wo_children.push_back({round_node_child, hollow_action_node_child});
            } else {
                throw logic_error(
                    "Invalid node type while building hollow tree (MP): " +
                    round_node_child->getTypeString()
                );
            }

            hollow_children.push_back(hollow_child);
        }

        hollow_node->setChildren(actions, hollow_children);
    }


    // --- Phase 2: build remaining subtrees in parallel ---
    #pragma omp parallel for schedule(dynamic)
    for (size_t i = 0; i < nodes_wo_children.size(); ++i) {
        { // build children for hollow node
            auto node_data = nodes_wo_children[i];
            auto round_node = node_data.round_node;
            auto hollow_node_wo_children = node_data.hollow_node;

            // build a node with children, then move the children
            /*
            HollowTreeBuilder builder;
            shared_ptr<HollowActionNode> hollow_node_with_children = builder.build(
                round_node,
                cards_key_store,
                player_equity_store
            );
            hollow_node_wo_children->setChildren(
                hollow_node_with_children->getChildrenActions(),
                hollow_node_with_children->getChildren()
            );
            */

            // for each child of the node, build a hollow node through stack
            const vector<int>& actions = round_node->getLegalActions();
            vector<shared_ptr<HollowRoundNode>> hollow_children;
            for (int action : actions) {
                auto round_node_child = round_node->applyActionLimitChances(action);
                round_node_child = cycle_through_chance(round_node_child);
                shared_ptr<HollowRoundNode> hollow_child;
                if (round_node_child->getType() == GameNode::Type::Terminal) {
                    hollow_child = HollowTreeBuilder::makeHollowTerminalNode(
                        round_node_child->getRoundView(),
                        player_equity_store
                    );
                } else {
                    HollowTreeBuilder builder;
                    hollow_child = builder.build(
                        round_node_child, cards_key_store, player_equity_store
                    );
                }
                hollow_children.push_back(hollow_child);
            }
            hollow_node_wo_children->setChildren(actions, hollow_children);
        }
    }

    validateHollowTree(*root_hollow_node);
    return root_hollow_node;
}


shared_ptr<HollowRoundNode> HollowTreeBuilder::buildHollowTreeRecursive(
    shared_ptr<const RoundNode> root_node,
    shared_ptr<ClusterCardsKeyStore> cards_key_store,
    shared_ptr<PlayerEquityStore> player_equity_store
) {
    if (!root_node) {
        throw invalid_argument("Root node cannot be null");
    }

    shared_ptr<const RoundNode> node = root_node;

    const auto& round_view = node->getRoundView();
    if (node->getType() == GameNode::Type::Chance) {
        // move to the first child of the chance node
        // chances do not affect tree structure of the player actions
        const vector<int>& actions = node->getLegalActions();
        int action = actions.front();
        node = node->applyActionLimitChances(action);
        return buildHollowTreeRecursive(node, cards_key_store, player_equity_store);

    } else if (node->getType() == GameNode::Type::Terminal) {
        return makeHollowTerminalNode(round_view, player_equity_store);

    } else if (node->getType() == GameNode::Type::Decision) {
        // recursively build tree for each child of the decision node
        vector<shared_ptr<HollowRoundNode>> children;
        const vector<int>& actions = node->getLegalActions();
        for (int action : actions) {
            shared_ptr<const RoundNode> child = node->applyActionLimitChances(action);
            shared_ptr<HollowRoundNode> child_node = buildHollowTreeRecursive(
                child, cards_key_store, player_equity_store
            );
            children.push_back(child_node);
        }

        return make_shared<HollowActionNode>(
            round_view.getCurrentStage(),
            round_view.getCurrentPlayerIdx(),
            round_view.getVoluntaryActionHistory(),
            cards_key_store,
            actions,
            children
        );

    } else {
        throw logic_error("Invalid node type while building hollow tree: " + node->getTypeString());
    }
}


shared_ptr<HollowRoundNode> HollowTreeBuilder::buildHollowTreeStack(
    shared_ptr<const RoundNode> root_node,
    shared_ptr<ClusterCardsKeyStore> cards_key_store,
    shared_ptr<PlayerEquityStore> player_equity_store
) {
    HollowTreeBuilder builder;
    return builder.build(
        std::move(root_node),
        std::move(cards_key_store),
        std::move(player_equity_store)
    );
}