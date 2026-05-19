#include "solver/metrics/matchup_strategies_ranged.h"
#include "hand_data/hand.h"
#include "solver/mixed_cards_node/mc_live_cards_helper.h"
#include <stdexcept>

namespace {

void accumulateEv(
    vector<double>& acc,
    const vector<double>& ev,
    double scale
) {
    for (size_t i = 0; i < acc.size(); ++i) {
        acc[i] += ev[i] * scale;
    }
}

}

MatchupStrategiesRanged::MatchupStrategiesRanged(
    int n_players,
    unordered_map<int, shared_ptr<StrategyInterface>> player_strategies,
    shared_ptr<mc::MixedCardsRoundNode> root_node,
    unordered_map<int, HandRange> preflop_ranges,
    array<uint8_t, 3> flop_cards,
    shared_ptr<mc::IEquityMap> equity_map
) :
    computed_(false),
    live_cards_helper_(flop_cards),
    root_node_(std::move(root_node)),
    equity_map_(equity_map ? equity_map : make_shared<mc::TwoPlayerEquityMap>()),
    flop_cards_(flop_cards),
    player_strategies_(std::move(player_strategies)),
    preflop_ranges_(std::move(preflop_ranges)),
    root_range_(),
    n_players_(n_players),
    evs_(n_players, 0),
    strategy_misses_(0),
    strategy_hits_(0)
{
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

    evs_ = dfsEvaluate(root_node_, root_range_);

    computed_ = true;
}

vector<double> MatchupStrategiesRanged::dfsEvaluate(
    const shared_ptr<mc::MixedCardsRoundNode>& node,
    const JointHandRange& players_range
) const {
    if (node->isTerminal()) {
        if (auto fold = dynamic_pointer_cast<mc::TerminalNodeFold>(node)) {
            return computeEV_Fold(fold, players_range);
        } else if (auto eq = dynamic_pointer_cast<mc::TerminalNodeEquity>(node)) {
            return computeEV_Equity(eq, players_range);
        } else {
            throw logic_error("MatchupStrategiesRanged: terminal node is not a fold or equity node");
        }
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
        accumulateEv(evs, child_ev, prob);
    }
    return evs;
}

vector<double> MatchupStrategiesRanged::computeEV_Decision(
    shared_ptr<mc::DecisionNode> decision_node,
    const JointHandRange& players_range
) const {
    // for each hand in the acting player range
    // compute probability of taking each legal action
    const auto& legal_actions = decision_node->getLegalActions();
    const auto& children = decision_node->getChildren();
    int player_index = decision_node->getPlayerIndex();

    // some of these have probability 0 from flop and exploiter sample dead cards
    // we need to filter them
    vector<Hand> hands = players_range.getPlayerHands(player_index);
    vector<double> p_hands = players_range.getPlayerHandProbabilities(player_index);

    // top level vector is for each action
    // inner vector is for each hand
    vector<vector<double>> p_actions_given_hands(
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
        double p_hand = p_hands[h_i];
        if (p_hand == 0.0) { continue; }

        const Hand& hand = hands[h_i];
        optional<vector<double>> strategy_opt = player_strategy->getStrategy(
            decision_node->getStage(),
            player_index,
            hand, community_cards,
            decision_node->getActionHistory()
        );

        if (strategy_opt.has_value()) {
            assert(strategy_opt->size() == legal_actions.size());
            ++strategy_hits_;
            for (size_t a_i = 0; a_i < legal_actions.size(); ++a_i) {
                double p_action_given_hand = strategy_opt->at(a_i);
                p_actions_given_hands[a_i][h_i] = p_action_given_hand;
            }
        } else {
            ++strategy_misses_;
            const double u = 1.0 / double(legal_actions.size());
            for (size_t a_i = 0; a_i < legal_actions.size(); ++a_i) {
                p_actions_given_hands[a_i][h_i] = u;
            }
        }
    }

    vector<double> p_actions(legal_actions.size(), 0);
    for (size_t a_i = 0; a_i < legal_actions.size(); ++a_i) {
        vector<double>& p_action_given_hands = p_actions_given_hands[a_i];
        for (size_t h_i = 0; h_i < hands.size(); ++h_i) {
            double p_hand = p_hands[h_i];
            double p_action_given_hand = p_action_given_hands[h_i];
            p_actions[a_i] += p_hand * p_action_given_hand;
        }
    }

    vector<double> evs(n_players_, 0.0);
    for (size_t a_i = 0; a_i < legal_actions.size(); ++a_i) {
        shared_ptr<mc::MixedCardsRoundNode> child = children[a_i];

        vector<double> p_action_given_hand = p_actions_given_hands[a_i];
        JointHandRange child_range = players_range;
        child_range.updateGivenAction(player_index, p_action_given_hand);

        vector<double> child_ev = dfsEvaluate(child, child_range);
        accumulateEv(evs, child_ev, p_actions[a_i]);
    }
    return evs;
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
        accumulateEv(value, sample_ev, probability);
    }
    return value;
}
