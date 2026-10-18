#include "solver/metrics/matchup_strategies_ranged.h"
#include "hand_data/hand.h"
#include "solver/compute_tree/utils.h"
#include "solver/mixed_cards_node/live_cards_helper.h"
#include "solver/mixed_cards_node/mixed_nodes_utils.h"
#include "solver/mixed_cards_node/range_cards_data.h"
#include <omp.h>
#include <stdexcept>

MatchupStrategiesRanged::MatchupStrategiesRanged(
    int n_players,
    unordered_map<int, shared_ptr<StrategyInterface>> player_strategies,
    shared_ptr<mc::MixedCardsRoundNode> root_node,
    unordered_map<int, HandRange> preflop_ranges,
    array<uint8_t, 3> flop_cards,
    shared_ptr<IEquityMap> equity_map
) :
    computed_(false),
    live_cards_helper_(flop_cards),
    root_node_(dynamic_pointer_cast<mc::DecisionNode>(root_node)),
    equity_map_(equity_map ? equity_map : make_shared<mc::TwoPlayerEquityMap>()),
    flop_cards_(flop_cards),
    player_strategies_(std::move(player_strategies)),
    preflop_ranges_(std::move(preflop_ranges)),
    root_range_(),
    n_players_(n_players),
    evs_(n_players, 0)
{
    if (!root_node_) {
        throw logic_error("MatchupStrategiesRanged: root node is not a decision node");
    }

    live_cards_helper_.setHands({}); // all players are considered as a range

    vector<optional<HandRange>> ranges_vec(n_players_, nullopt);
    for (const auto& [player_idx, range] : preflop_ranges_) {
        ranges_vec[player_idx] = range;
    }

    const vector<uint8_t> flop_dead = {
        flop_cards_[0],
        flop_cards_[1],
        flop_cards_[2],
    };
    root_range_ = JointHandRange(ranges_vec, flop_dead);
}


void MatchupStrategiesRanged::compute(bool mp) {
    if (computed_) {
        return;
    }

    if (mp) {
        evs_ = mpEvaluate(root_node_, root_range_);
    } else {
        evs_ = dfsEvaluate(root_node_, root_range_);
    }

    computed_ = true;
}

vector<double> MatchupStrategiesRanged::dfsEvaluate(
    const shared_ptr<mc::MixedCardsRoundNode>& node,
    const JointHandRange& players_range
) const {
    if (node->isTerminal()) {
        auto terminal_node = static_pointer_cast<mc::TerminalNode>(node);
        return computeEV_Terminal(terminal_node, players_range);
    } else if (node->isDecision()) {
        auto decision_node = static_pointer_cast<mc::DecisionNode>(node);
        return computeEV_Decision(decision_node, players_range);
    
    } else  if (node->isChance()) {    
        auto chance = static_pointer_cast<mc::ChanceNode>(node);
        return computeEV_Chance(chance, players_range);
    } else {
        throw logic_error("MatchupStrategiesRanged: unknown node type");
    }
}

vector<double> MatchupStrategiesRanged::computeEV_Chance(
    shared_ptr<mc::ChanceNode> chance_node,
    const JointHandRange& players_range
) const {
    const auto& children = chance_node->getChildren();
    const auto& child_cards_probs = chance_node->getChildrenCardsProbs(
        live_cards_helper_,
        players_range
    );

    vector<double> evs(n_players_, 0.0);
    for (size_t i = 0; i < child_cards_probs.size(); ++i) {
        shared_ptr<mc::MixedCardsRoundNode> child = children[i];
        auto [card, prob] = child_cards_probs[i];
        JointHandRange child_range = players_range;
        child_range.updateGivenDeadCard(card);
        vector<double> child_ev = dfsEvaluate(child, child_range);
        compute_utils::accumulate(evs, child_ev, prob);
    }
    return evs;
}

MatchupStrategiesRanged::HandActionProbabilities 
MatchupStrategiesRanged::computeHandActionProbabilities(
    const shared_ptr<mc::DecisionNode>& decision_node,
    const JointHandRange& players_range
) const {
    HandActionProbabilities result;

    // for each hand in the acting player range
    // compute probability of taking each legal action
    const auto& legal_actions = decision_node->getLegalActions();
    int player_index = decision_node->getPlayerIndex();

    // some of these have probability 0 from flop and exploiter sample dead cards
    // we need to filter them
    const vector<Hand>& hands = players_range.getPlayerHands(player_index);
    result.p_hands = players_range.getPlayerHandProbabilities(player_index);

    // top level vector is for each action
    // inner vector is for each hand
    result.p_actions_given_hands = vector<vector<double>>(
        legal_actions.size(), vector<double>(hands.size(), 0.0)
    );

    // these community cards may collide with hands in the range
    // range is build for preflop
    vector<uint8_t> community_cards = 
        decision_node->getCommunityCards(
            live_cards_helper_
        );

    shared_ptr<StrategyInterface> player_strategy = player_strategies_.at(player_index);

    for (size_t h_i = 0; h_i < hands.size(); ++h_i) {
        double p_hand = result.p_hands[h_i];
        if (p_hand == 0.0) { continue; }

        const Hand& hand = hands[h_i];
        optional<vector<double>> strategy_opt = player_strategy->getStrategy(
            decision_node->getStage(),
            hand, community_cards,
            decision_node->getActionHistory()
        );

        if (strategy_opt.has_value()) {
            assert(strategy_opt->size() == legal_actions.size());
            ++strategy_hits_;
            for (size_t a_i = 0; a_i < legal_actions.size(); ++a_i) {
                double p_action_given_hand = strategy_opt->at(a_i);
                result.p_actions_given_hands[a_i][h_i] = p_action_given_hand;
            }
        } else {
            ++strategy_misses_;
            const double u = 1.0 / double(legal_actions.size());
            for (size_t a_i = 0; a_i < legal_actions.size(); ++a_i) {
                result.p_actions_given_hands[a_i][h_i] = u;
            }
        }
    }

    result.p_actions = vector<double>(legal_actions.size(), 0);
    for (size_t a_i = 0; a_i < legal_actions.size(); ++a_i) {
        vector<double>& p_action_given_hands = 
            result.p_actions_given_hands[a_i];
        
        for (size_t h_i = 0; h_i < hands.size(); ++h_i) {
            double p_hand = result.p_hands[h_i];
            double p_action_given_hand = p_action_given_hands[h_i];
            result.p_actions[a_i] += p_hand * p_action_given_hand;
        }
    }

    return result;
}

vector<double> MatchupStrategiesRanged::computeEV_Decision(
    shared_ptr<mc::DecisionNode> decision_node,
    const JointHandRange& players_range
) const {
    const vector<int>& legal_actions = decision_node->getLegalActions();
    HandActionProbabilities hand_action_probabilities = 
        computeHandActionProbabilities(
            decision_node, players_range
        );

    const int player_index = decision_node->getPlayerIndex();
    const vector<double>& p_actions = hand_action_probabilities.p_actions;
    const vector<vector<double>>& p_actions_given_hands = 
        hand_action_probabilities.p_actions_given_hands;

    const auto& children = decision_node->getChildren();
    vector<double> evs(n_players_, 0.0);
    for (size_t a_i = 0; a_i < legal_actions.size(); ++a_i) {
        if (p_actions[a_i] == 0.0) { continue; }

        shared_ptr<mc::MixedCardsRoundNode> child = children[a_i];

        JointHandRange child_range = players_range;
        child_range.updateGivenAction(player_index, p_actions_given_hands[a_i]);

        vector<double> child_ev = dfsEvaluate(child, child_range);
        compute_utils::accumulate(evs, child_ev, p_actions[a_i]);
    }
    return evs;
}

vector<double> MatchupStrategiesRanged::computeEV_Terminal(
    shared_ptr<mc::TerminalNode> terminal_node,
    const JointHandRange& players_range
) const {
    if (auto fold = dynamic_pointer_cast<mc::TerminalNodeFold>(terminal_node)) {
        return computeEV_Fold(fold, players_range);
    } else if (auto eq = dynamic_pointer_cast<mc::TerminalNodeEquity>(terminal_node)) {
        return computeEV_Equity(eq, players_range);
    } else {
        throw logic_error("MatchupStrategiesRanged: unknown terminal node type");
    }
}

vector<double> MatchupStrategiesRanged::computeEV_Fold(
    shared_ptr<mc::TerminalNodeFold> node,
    const JointHandRange&
) const {
    return node->getRoundEV();
}

vector<double> MatchupStrategiesRanged::computeEV_Equity(
    shared_ptr<mc::TerminalNodeEquity> node,
    const JointHandRange& players_range
) const {
    const JointHandRange::HandRangeData hand_range_data = players_range.getHandRangeData();

    vector<double> value(n_players_, 0.0);
    for (size_t i = 0; i < hand_range_data.joint_hands.size(); ++i) {
        const double probability = hand_range_data.probabilities[i];
        if (probability == 0.0) {
            continue;
        }

        vector<Hand> seat_hands(n_players_, EMPTY_HAND);
        vector<Hand> alive_hands;
        for (size_t j = 0; j < hand_range_data.joint_hands[i].size(); ++j) {
            const int player_idx = hand_range_data.player_idxs[j];
            const Hand& hand = hand_range_data.joint_hands[i][j];
            seat_hands[player_idx] = hand;
            alive_hands.push_back(hand);
        }

        const vector<double> sample_ev = node->getRoundEV(
            seat_hands,
            live_cards_helper_,
            *equity_map_
        );
        compute_utils::accumulate(value, sample_ev, probability);
    }
    return value;
}


vector<double> MatchupStrategiesRanged::mpEvaluate(
    const shared_ptr<mc::MixedCardsRoundNode>& node,
    const JointHandRange& players_range
) const {

    int n_threads = omp_get_max_threads();
    int frontier_target = n_threads * 8;
    BfsComputeData bfs_compute_data = buildComputeTree(node, players_range, frontier_target);
    
    // process the pending compute through standard dfs compute
    #pragma omp parallel for schedule(dynamic)
    for (size_t i = 0; i < bfs_compute_data.compute_to_process.size(); ++i) {
        ComputeInput input = bfs_compute_data.compute_to_process[i];
        auto input_compute_node = bfs_compute_data.pending_compute_nodes[i];

        vector<double> ev = dfsEvaluate(input.node, input.range);
        input_compute_node->addValueChild(std::move(ev), 1.0);
    }


    return bfs_compute_data.compute_root->evaluate();
}

MatchupStrategiesRanged::BfsComputeData MatchupStrategiesRanged::buildComputeTree(
    const shared_ptr<mc::MixedCardsRoundNode>& node,
    const JointHandRange& players_range,
    size_t nodes_to_eval_target
) const {
    BfsComputeData result;

    result.compute_root = make_shared<WeightedSumNodeVector>();

    result.compute_to_process.push_back(ComputeInput{node, players_range});
    result.pending_compute_nodes.push_back(result.compute_root);
    
    // fill the queue until we have enough nodes to evaluate
    while (result.compute_to_process.size() < nodes_to_eval_target) {
        ComputeInput input = result.compute_to_process.front();
        result.compute_to_process.pop_front();

        auto input_compute_node = result.pending_compute_nodes.front();
        result.pending_compute_nodes.pop_front();

        if (input.node->isChance()) {
            shared_ptr<mc::ChanceNode> chance_node = static_pointer_cast<mc::ChanceNode>(input.node);
            traverseBfs_Chance(input_compute_node, chance_node, input.range, result);

        } else if (input.node->isDecision()) {
            shared_ptr<mc::DecisionNode> decision_node = static_pointer_cast<mc::DecisionNode>(input.node);
            traverseBfs_Decision(input_compute_node, decision_node, input.range, result);

        } else if (input.node->isTerminal()) {
            throw logic_error(
                "MatchupStrategiesRanged: terminal node should not be in the queue of bfsComputeTree"
            );
        } else {
            throw logic_error("MatchupStrategiesRanged: unknown node type");
        }
    }

    return result;
}



void MatchupStrategiesRanged::traverseBfs_Chance(
    shared_ptr<WeightedSumNodeVector> compute_tree_node,
    shared_ptr<mc::ChanceNode> chance_node,
    const JointHandRange& players_range,
    BfsComputeData& bfs_compute_data
) const {
    auto& compute_to_process = bfs_compute_data.compute_to_process;
    auto& pending_compute_nodes = bfs_compute_data.pending_compute_nodes;

    const auto& children =  chance_node->getChildren();
    const auto& child_cards_probs = chance_node->getChildrenCardsProbs(
        live_cards_helper_,
        players_range
    );

    for (size_t i = 0; i < child_cards_probs.size(); ++i) {
        shared_ptr<mc::MixedCardsRoundNode> child = children[i];
        
        auto [card, prob] = child_cards_probs[i];
        
        JointHandRange child_range = players_range;
        child_range.updateGivenDeadCard(card);

        if (child->isTerminal()) {
            vector<double> ev = computeEV_Terminal(
                static_pointer_cast<mc::TerminalNode>(child),
                child_range
            );
            compute_tree_node->addValueChild(std::move(ev), prob);
        } else {
            auto child_node = make_shared<WeightedSumNodeVector>();
            compute_to_process.push_back(
                ComputeInput{child, std::move(child_range)}
            );
            pending_compute_nodes.push_back(child_node);
            compute_tree_node->addNodeChild(child_node, prob);
        }
    }
}


void MatchupStrategiesRanged::traverseBfs_Decision(
    shared_ptr<WeightedSumNodeVector> compute_tree_node,
    shared_ptr<mc::DecisionNode> decision_node,
    const JointHandRange& players_range,
    BfsComputeData& bfs_compute_data
) const {

    auto& compute_to_process = bfs_compute_data.compute_to_process;
    auto& pending_compute_nodes = bfs_compute_data.pending_compute_nodes;

    const auto& children = decision_node->getChildren();
    const auto& legal_actions = decision_node->getLegalActions();
    HandActionProbabilities hand_action_probabilities = 
        computeHandActionProbabilities(
            decision_node, players_range
        );

    const int player_index = decision_node->getPlayerIndex();
    const vector<double>& p_actions = hand_action_probabilities.p_actions;
    const vector<vector<double>>& p_actions_given_hands = 
        hand_action_probabilities.p_actions_given_hands;

    for (size_t a_i = 0; a_i < legal_actions.size(); ++a_i) {
        double prob = p_actions[a_i];

        if (prob == 0.0) { continue; }

        shared_ptr<mc::MixedCardsRoundNode> child = children[a_i];
        JointHandRange child_range;

        // terminal non-showdown nodes dont need a proper range
        if (!child->isTerminal() || child->isShowdown()) {
            child_range = players_range;
            child_range.updateGivenAction(player_index, p_actions_given_hands[a_i]);
        }

        if (child->isTerminal()) {
            vector<double> ev = computeEV_Terminal(
                static_pointer_cast<mc::TerminalNode>(child),
                child_range
            );
            compute_tree_node->addValueChild(std::move(ev), prob);

        } else {
            auto child_compute_node = make_shared<WeightedSumNodeVector>();
            compute_to_process.push_back(
                ComputeInput{child, std::move(child_range)}
            );
            pending_compute_nodes.push_back(child_compute_node);
            compute_tree_node->addNodeChild(child_compute_node, prob);
        }
    }
}