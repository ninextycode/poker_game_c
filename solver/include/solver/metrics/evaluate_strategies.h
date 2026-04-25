#pragma once

#include <memory>
#include <unordered_map>
#include <vector>

#include "solver/metrics/strategy_interface.h"
#include "solver/mixed_cards_node/mixed_cards_round_node.h"

using namespace std;

class EvaluateStrategies {
public:
    using CI = mixed_cards::CardsDataView;

    EvaluateStrategies(
        int n_players,
        shared_ptr<mixed_cards::MixedCardsRoundNode> root_node,
        unordered_map<int, shared_ptr<StrategyInterface<CI>>> player_strategies
    );

    ~EvaluateStrategies() = default;

    // Non-const: strategy providers may refresh normalized caches on lookup.
    vector<double> evaluate();

    size_t getStrategyMisses() const { return strategy_misses_; }
    size_t getStrategyHits() const { return strategy_hits_; }
private:
    const vector<double>& uniformProbs(size_t n);
    vector<double> dfsEvaluate(const shared_ptr<mixed_cards::MixedCardsRoundNode>& node);

    shared_ptr<mixed_cards::MixedCardsRoundNode> root_node_;
    unordered_map<int, shared_ptr<StrategyInterface<CI>>> player_strategies_;
    int n_players_;

    size_t strategy_misses_ = 0;
    size_t strategy_hits_ = 0;

    static thread_local inline unordered_map<int, vector<double>> uniform_probs_;
};
