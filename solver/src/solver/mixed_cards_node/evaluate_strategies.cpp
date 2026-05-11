#include "solver/metrics/evaluate_strategies.h"
#include "solver/round_cards/joint_hand_range.h"

#include <random>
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

}  // namespace


const vector<double>& EvaluateStrategies::uniformProbs(size_t n) const {
    if (n == 0) {
        throw logic_error("EvaluateStrategy: no children at internal node");
    }
    vector<double>& probs = uniform_probs_[n];
    if (probs.empty()) { probs.resize(n, 1.0 / double(n)); }
    return probs;
}


EvaluateStrategies::EvaluateStrategies(
    int n_players,
    unordered_map<int, shared_ptr<StrategyInterface>> player_strategies,
    unordered_map<int, HandRange> preflop_ranges,
    shared_ptr<mc::MixedCardsRoundNode> root_node,
    shared_ptr<mc::CardsData> cards_data
) :
    root_node_(std::move(root_node)),
    cards_data_(std::move(cards_data)),
    player_strategies_(std::move(player_strategies)),
    preflop_ranges_(std::move(preflop_ranges)),
    n_players_(n_players)
{
    for (const auto& [player_idx, _] : player_strategies_) {
        evs_[player_idx] = 0.0;
    }

    vector<optional<HandRange>> ranges_vec(n_players_, nullopt);
    for (const auto& [player_idx, range] : preflop_ranges_) {
        ranges_vec[player_idx] = range;
    }
    JointHandRange root_range(ranges_vec, cards_data_->getFlop());
    
    JointHandRange::HandRangeData hand_range_data = root_range.getHandRangeData();

    // get theoretical probabilities for each sampled situation
    for (size_t i = 0; i < hand_range_data.joint_hands.size(); ++i) {
        double probability = hand_range_data.probabilities[i];
        const vector<Hand>& hands = hand_range_data.joint_hands[i];
        players_hands_random_.push_back({probability, hands});
    }

    random_device rd;
    mt19937 gen(rd());
    shuffle(players_hands_random_.begin(), players_hands_random_.end(), gen);
}

void EvaluateStrategies::sampleCompute(int n_samples, bool mp) {
    if (players_hands_random_.empty()) {
        return;
    }

    if (n_samples == -1) {
        n_samples = int(players_hands_random_.size());
    } else {
        n_samples = std::min(n_samples, int(players_hands_random_.size()));
    }

    unordered_map<int, double> weighted_sum_evs;
    double new_sample_prob_mass = 0.0;

    vector<double> probs(n_samples);
    vector<vector<Hand>> hands_samples(n_samples);

    for (int i = 0; i < n_samples; ++i) {
        auto [prob, hands_vec] = players_hands_random_.back();
        players_hands_random_.pop_back();
        probs[i] = prob;
        hands_samples[i] = hands_vec;
        new_sample_prob_mass += prob;
    }


    #pragma omp parallel for schedule(dynamic) if(mp)
    for (int i = 0; i < n_samples; ++i) {
        const vector<Hand>& hands_vec = hands_samples[i];

        double ev = exp_sample.computeExploiterEV();

        evs[i] = ev;
    }

    for (int i = 0; i < n_samples; ++i) {
        weighted_sum_evs += evs[i] * probs[i];
    }

    exploiter_ev_ = exploiter_ev_ * prob_mass_of_sampled_ + weighted_sum_evs;
    prob_mass_of_sampled_ += new_sample_prob_mass;
    exploiter_ev_ /= prob_mass_of_sampled_;
}




vector<double> EvaluateStrategies::evaluate() const {
    if (!root_node_) {
        throw logic_error("EvaluateStrategy: null root");
    }
    return dfsEvaluate(root_node_);
}

vector<double> EvaluateStrategies::dfsEvaluate(
    const shared_ptr<mixed_cards::MixedCardsRoundNode>& node
) const  {
    // dfs stack is implicit in the recursive calls
    // iteratively run full evaluation of each child, to terminal nodes
    if (!node) {
        throw logic_error("EvaluateStrategy: null node in traversal");
    }

    if (node->isTerminal()) {
        auto term = static_pointer_cast<mixed_cards::TerminalNode>(node);
        return term->getRoundEV();

    } else if (node->isDecision()) {
        auto decision_node = static_pointer_cast<mixed_cards::DecisionNode>(node);
        const auto& children = decision_node->getChildren();
        const size_t n_children = children.size();

        if (n_children == 0) {
            throw logic_error("EvaluateStrategy: DecisionNode with no children");
        }

        const shared_ptr<StrategyInterface>& strategy_ptr =
            player_strategies_.at(decision_node->getPlayerIndex());

        const auto& cards_view = decision_node->getCardsDataView();
        optional<vector<double>> strategy_prob_opt = 
            strategy_ptr->getStrategy(
                decision_node->getStage(),
                decision_node->getPlayerIndex(),
                cards_view.getHand(),
                cards_view.getCommunityCards(),
                decision_node->getActionHistory()
            );

        const vector<double>& strategy_prob = 
            strategy_prob_opt.has_value()
                ? strategy_prob_opt.value() 
                : uniformProbs(n_children);

        if (strategy_prob.size() != n_children) {
            throw logic_error(
                "EvaluateStrategies: strategy length does not match child count"
            );
        }

        vector<double> value(n_players_, 0.0);
        for (size_t i = 0; i < n_children; ++i) {
            accumulateEv(value, dfsEvaluate(children[i]), strategy_prob[i]);
        }
        return value;

    } else if (node->isChance()) {
        auto chance = static_pointer_cast<mixed_cards::ChanceNode>(node);
        const auto& children = chance->getChildren();

        const size_t n_children = children.size();
        if (n_children == 0) {
            throw logic_error("EvaluateStrategy: ChanceNode with no children");
        }

        // with mixed cards chance node, use uniform probability for all children
        const double p = chance->getProbability();
        vector<double> value(n_players_, 0.0);
        for (size_t i = 0; i < n_children; ++i) {
            accumulateEv(value, dfsEvaluate(children[i]), p);
        }

        return value;
    } else {
        throw logic_error("EvaluateStrategy: unknown MixedCardsRoundNode subtype");
    }
}
