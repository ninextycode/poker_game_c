#pragma once

#include <memory>
#include <unordered_map>
#include <vector>

#include "solver/metrics/strategy_interface.h"
#include "solver/mixed_cards_node/mixed_cards_round_node.h"
#include "solver/round_cards/hand_range.h"


using namespace std;
namespace mc = mixed_cards;


class EvaluateStrategies {
public:
    using CI = mc::CardsDataView;

    EvaluateStrategies(
        int n_players,
        unordered_map<int, shared_ptr<StrategyInterface>> player_strategies,
        unordered_map<int, HandRange> preflop_ranges,
        shared_ptr<mc::MixedCardsRoundNode> root_node,
        shared_ptr<mc::CardsData> cards_data
    );

    ~EvaluateStrategies() = default;

    unordered_map<int, double> getEVs() const { return evs_; }

    void sampleCompute(int n_samples = -1, bool mp = false);

    size_t getStrategyMisses() const { return strategy_misses_; }
    size_t getStrategyHits() const { return strategy_hits_; }
private:
    const vector<double>& uniformProbs(size_t n) const;
    vector<double> dfsEvaluate(
        const shared_ptr<mc::MixedCardsRoundNode>& node
    ) const;

    shared_ptr<mc::MixedCardsRoundNode> root_node_;
    shared_ptr<mc::CardsData> cards_data_;
    
    vector<int> player_indices_;
    unordered_map<int, shared_ptr<StrategyInterface>> player_strategies_;
    unordered_map<int, HandRange> preflop_ranges_;
    
    vector<pair<double, vector<Hand>>> players_hands_random_;
    double prob_mass_of_sampled_;

    int n_players_;
    
    unordered_map<int, double> evs_;

    mutable size_t strategy_misses_ = 0;
    mutable size_t strategy_hits_ = 0;

    static thread_local inline unordered_map<int, vector<double>> uniform_probs_;
};


