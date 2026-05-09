#include "solver/mixed_cards_node/mc_tree_builder.h"

#include "abstract/nodes/game_node.h"
#include "hand_data/card.h"
#include "round_view/round_view.h"

#include <chrono>
#include <stdexcept>
#include <utility>
#include <iostream>

using namespace std;

using namespace mixed_cards;


shared_ptr<MixedCardsRoundNode> TreeBuilder::makeMixedCardsNode(
    shared_ptr<const RoundNode> round_node,
    uint8_t turn_live_index,
    uint8_t river_live_index
) {
    switch (round_node->getType()) {
        case GameNode::Type::Decision:
            return makeDecisionNode(
                round_node->getRoundView(),
                turn_live_index,
                river_live_index
            );
        case GameNode::Type::Terminal:
            return makeTerminalNode(
                round_node->getRoundView(),
                turn_live_index,
                river_live_index
            );
        case GameNode::Type::Chance:
            return makeChanceNode();
        default:
            throw logic_error("Unexpected RoundNode type");
    }
}

shared_ptr<MixedCardsRoundNode> TreeBuilder::makeTerminalNode(
    const RoundView& rv,
    uint8_t turn_live_index,
    uint8_t river_live_index
) {
    const vector<int> active = rv.getPlayersNotFolded();

    shared_ptr<MixedCardsRoundNode> t;
    if (active.size() == 1) {
        t = make_shared<TerminalNodeFold>(rv.getPotsBB(), active[0], rv.getPlayerBetsBBTotal());
    } else {
        t = make_shared<TerminalNodeEquity>(
            rv.getPotsBB(),
            rv.getPlayerBetsBBTotal(),
            cards_data_,
            turn_live_index,
            river_live_index
        );
    }

    return t;
}

shared_ptr<MixedCardsRoundNode> TreeBuilder::makeDecisionNode(
    const RoundView& rv,
    uint8_t turn_live_index,
    uint8_t river_live_index
) {
    return make_shared<DecisionNode>(
        rv.getCurrentStage(),
        rv.getCurrentPlayerIdx(),
        rv.getVoluntaryActionHistory(),
        CardsDataView(
            *cards_data_,
            rv.getCurrentPlayerIdx(),
            rv.getCurrentStage(),
            turn_live_index,
            river_live_index
        )
    );
}

shared_ptr<MixedCardsRoundNode> TreeBuilder::makeChanceNode() {
    return make_shared<ChanceNode>();
}


void TreeBuilder::reportProgressIfNeeded(bool force) {
    if (!progress_callback_) {
        return;
    }
    if (progress_callback_freq_ == 0) {
        return;
    }

    if (
        force
        || progress_.round_nodes_visited % progress_callback_freq_ == 0
    ) {
        progress_.pending_stack_size = static_cast<uint64_t>(pending_nodes_stack_.size());
        progress_callback_(progress_);
    }
}

shared_ptr<MixedCardsRoundNode> TreeBuilder::build(
    shared_ptr<const RoundNode> root_node,
    shared_ptr<CardsData> cards_data,
    ProgressCallback progress_callback,
    uint64_t progress_callback_freq
) {
    if (!root_node) {
        throw invalid_argument("Root node cannot be null");
    }
    if (!cards_data) {
        throw invalid_argument("Cards data cannot be null");
    }

    // Root = first decision on the flop: no voluntary actions recorded on FLOP yet (mirrors
    // `GameInfo` / `RoundView::getVoluntaryActionHistory()` flop line).
    const RoundActions& voluntary_actions = root_node->getRoundView().getVoluntaryActionHistory();
    const bool flop_has_actions = !voluntary_actions[Stage::FLOP].empty();
    if (
        root_node->getType() != GameNode::Type::Decision
        || root_node->getRoundView().getCurrentStage() != Stage::FLOP
        || flop_has_actions
    ) {
        throw logic_error(
            "Root node should be a flop decision node before any flop actions"
        );
    }

    cards_data_ = std::move(cards_data);
    progress_callback_ = std::move(progress_callback);
    progress_callback_freq_ = progress_callback_freq == 0 ? 1 : progress_callback_freq;

    progress_ = TreeBuildProgress{};
    progress_.start_time = chrono::steady_clock::now();
    pending_nodes_stack_.clear();

    shared_ptr<MixedCardsRoundNode> root_mixed_cards_node = makeDecisionNode(
        root_node->getRoundView(),
        Card::NOT_SET,
        Card::NOT_SET
    );

    pending_nodes_stack_.emplace_back(
        PendingNode{
            root_node,
            root_mixed_cards_node,
            root_node->getLegalActions(),
            {},
            Card::NOT_SET,
            Card::NOT_SET
        }
    );

    while (!pending_nodes_stack_.empty()) {
        PendingNode& stack_top = pending_nodes_stack_.back();
        shared_ptr<const RoundNode> stack_top_round_node = stack_top.round_node;
        recordVisitRoundNode();

        if (stack_top.round_node->getType() == GameNode::Type::Terminal) {
            // Terminal node cannot enter the "pending" stack as it is 
            // immediately in a completed state
            throw logic_error("Terminal node cannot enter the pending stack");

        } else if (
            stack_top.round_node->getType() != GameNode::Type::Decision
            && stack_top.round_node->getType() != GameNode::Type::Chance
        ) {
            throw logic_error("Unexpected RoundNode type");
        }
    
        shared_ptr<MixedCardsRoundNode> stack_top_node = stack_top.mixed_cards_round_node;
        // cout << "stack size: " << pending_nodes_stack_.size();
        // cout << " round_node=" << static_cast<const void*>(stack_top.round_node.get());
        // cout << " mixed_cards_round_node=" << static_cast<const void*>(stack_top.mixed_cards_round_node.get());
        // cout << " stack top stage: " << std::to_string(
        //     static_cast<int>(stack_top_round_node->getRoundView().getCurrentStage())
        // );
        // cout << " stack top action type: " << RoundNode::actionTypeToString(stack_top_round_node->getActionType());
        // cout << " children: ";
        // cout << stack_top.completed_children.size();
        // cout << "/";
        // cout << stack_top.legal_actions.size();
        // cout << endl;

        if (stack_top.completed_children.size() == stack_top.legal_actions.size()) {
            // if PendingNode has finished building child nodes,
            // then we need to finalize adding all the children to
            // MixedCardsRoundNode and pop the PendingNode from the stack   
            
            if (!stack_top_node->hasChildren()) {
                throw logic_error("Stack top node has no children");
            }

            shared_ptr<NodeWithChildren> stack_top_node_with_children =
                static_pointer_cast<NodeWithChildren>(stack_top_node);

            stack_top_node_with_children->setChildren(
                stack_top.legal_actions,
                stack_top.completed_children
            );

            if (stack_top_round_node->getType() == GameNode::Type::Decision) {
                recordBuiltDecisionNode();
            } else if (stack_top_round_node->getType() == GameNode::Type::Chance) {
                recordBuiltChanceNode();
            }
            
            pending_nodes_stack_.pop_back();
            
            if (!pending_nodes_stack_.empty()) {
                // append the finished node to the parent node
                PendingNode& new_stack_top = pending_nodes_stack_.back();
                new_stack_top.completed_children.push_back(stack_top_node);
            }

        } else {
            // else keep processing children through actions
            int next_action_idx = stack_top.completed_children.size();
            int next_action = stack_top.legal_actions[next_action_idx];
            uint8_t child_turn_live_index = stack_top.turn_live_idx;
            uint8_t child_river_live_index = stack_top.river_live_idx;
            
            // for the parent node being a chance node, 
            // we need to move the action from "live index" domain to "card" domain
            if (stack_top_round_node->getType() == GameNode::Type::Chance) {
                int live_card_idx = next_action;

                // use getActionType instead of getCurrentStage to get the stage
                // the Stage changes only after the card is dealt
                RoundNode::ActionType action_type = stack_top_round_node->getActionType();
                if (action_type == RoundNode::ActionType::DEAL_TURN) {
                    next_action = cards_data_->getTurn(live_card_idx);
                    child_turn_live_index = live_card_idx;
                } else if (action_type == RoundNode::ActionType::DEAL_RIVER) {
                    next_action = cards_data_->getRiver(
                        stack_top.turn_live_idx, live_card_idx
                    );
                    child_river_live_index = live_card_idx;
                } else {
                    throw logic_error(
                        "Unexpected action type for chance node"
                        "Mixed cards tree expects only turn and river chance nodes"
                    );
                }
            }

            shared_ptr<const RoundNode> next_child = 
                stack_top.round_node->applyActionTyped(next_action);
          
            shared_ptr<MixedCardsRoundNode> next_mixed_cards_node =
                makeMixedCardsNode(
                    next_child,
                    child_turn_live_index,
                    child_river_live_index
                );
            
            if (next_child->getType() == GameNode::Type::Terminal) {
                // Terminal node does not enter the "pending" stack 
                // Append it as a child of the top of the stack node
                // the node at the top of the stack is not finished yet
                // so do not pop or push anything to the stack
                recordBuiltTerminal();
                stack_top.completed_children.push_back(next_mixed_cards_node);
            
            } else {
                vector<int> legal_actions;
                // for a child node being a chance node,
                // we need to store legal actions in "live cards" domain
                if (next_child->getType() == GameNode::Type::Chance) {
                    // live card indices are just integers in the range [0, n_live_cards)
                    // use getActionType instead of getCurrentStage to get the stage
                    // the Stage changes only after the card is dealt

                    RoundNode::ActionType action_type = next_child->getActionType();
                    int n_live_cards = 0;

                    if (action_type == RoundNode::ActionType::DEAL_TURN) {
                        n_live_cards = cards_data_->getNumberOfTurns();
                    } else if (action_type == RoundNode::ActionType::DEAL_RIVER) {
                        n_live_cards = cards_data_->getNumberOfRivers();
                    } else {
                        throw logic_error(
                            "Unexpected action type for chance node"
                            "Mixed cards tree expects only turn and river chance nodes"
                        );
                    }

                    for (int i = 0; i < n_live_cards; ++i) {
                        legal_actions.push_back(i);
                    }
                } else {
                    legal_actions = next_child->getLegalActions();
                }

                PendingNode new_pn = PendingNode{
                    next_child,
                    next_mixed_cards_node,
                    std::move(legal_actions),
                    {},
                    child_turn_live_index,
                    child_river_live_index
                };
                pending_nodes_stack_.push_back(std::move(new_pn));
            }
        }
    }

    bool force_report = true;
    reportProgressIfNeeded(force_report);
    
    return root_mixed_cards_node;
}


void TreeBuilder::recordVisitRoundNode() {
    ++progress_.round_nodes_visited;
    reportProgressIfNeeded();
}

void TreeBuilder::recordBuiltTerminal() {
    ++progress_.terminal_nodes_built;
}

void TreeBuilder::recordBuiltDecisionNode() {
    ++progress_.decision_nodes_built;
}

void TreeBuilder::recordBuiltChanceNode() {
    ++progress_.chance_nodes_built;
}
