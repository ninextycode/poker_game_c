#include "solver/metrics/evaluate_strategies.h"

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


const vector<double>& EvaluateStrategies::uniformProbs(size_t n) {
    if (n == 0) {
        throw logic_error("EvaluateStrategy: no children at internal node");
    }
    vector<double>& probs = uniform_probs_[n];
    if (probs.empty()) { probs.resize(n, 1.0 / double(n)); }
    return probs;
}


EvaluateStrategies::EvaluateStrategies(
    int n_players,
    shared_ptr<mixed_cards::MixedCardsRoundNode> root_node,
    unordered_map<int, shared_ptr<StrategyInterface<CI>>> player_strategies
) :
    root_node_(std::move(root_node)),
    player_strategies_(std::move(player_strategies)),
    n_players_(n_players)
{
    if (n_players_ <= 0) {
        throw logic_error("EvaluateStrategy: invalid number of players");
    }
}

vector<double> EvaluateStrategies::evaluate() {
    if (!root_node_) {
        throw logic_error("EvaluateStrategy: null root");
    }
    return dfsEvaluate(root_node_);
}

vector<double> EvaluateStrategies::dfsEvaluate(
    const shared_ptr<mixed_cards::MixedCardsRoundNode>& node
) {
    // dfs stack is implicit in the recursive calls
    // iteratively run full evaluation of each child, to terminal nodes

    if (!node) {
        throw logic_error("EvaluateStrategy: null node in traversal");
    }

    if (node->isTerminal()) {
        auto term = static_pointer_cast<mixed_cards::TerminalNode>(node);
        return term->getRoundEV();

    } else if (node->isDecision()) {
        auto decision = static_pointer_cast<mixed_cards::DecisionNode>(node);
        const auto& children = decision->getChildren();
        const size_t n_children = children.size();

        if (n_children == 0) {
            throw logic_error("EvaluateStrategy: DecisionNode with no children");
        }

        const auto& strategy_ptr = player_strategies_.at(decision->getPlayerIndex());
        
        StrategyEntry strategy_entry =
            strategy_ptr ?
                strategy_ptr->getStrategy(
                    decision->getStage(),
                    decision->getActionHistory(),
                    decision->getCardsDataView()
                ) :
                StrategyInterface<CI>::empty_strategy_entry_;

        const vector<double>& strategy_prob =
            strategy_entry.success ?
                strategy_entry.strategy :
                uniformProbs(n_children);

        if (strategy_ptr && !strategy_entry.success) {
            strategy_misses_++;
        } else if (strategy_ptr && strategy_entry.success) {
            strategy_hits_++;
        }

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

        // with mixed cards node, use uniform probability for all children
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
