#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

#include "hand_data/hand.h"
#include "solver/metrics/strategy_interface.h"
#include "solver/mixed_cards_node/mc_live_cards_helper.h"
#include "solver/mixed_cards_node/mc_range_cards_data.h"
#include "solver/mixed_cards_node/mixed_cards_round_node.h"
#include "solver/round_cards/hand_range.h"


using namespace std;
namespace mc = mixed_cards;


/** Preflop joint sampling + batched parallel evaluation (same role as `Exploitability`). */
class MatchupStrategies {
public:
    MatchupStrategies(
        int n_players,
        unordered_map<int, shared_ptr<StrategyInterface>> player_strategies,
        shared_ptr<mc::MixedCardsRoundNode> root_node,
        unordered_map<int, HandRange> preflop_ranges,
        array<uint8_t, 3> flop_cards,
        shared_ptr<mc::IEquityMap> equity_map = nullptr
    );

    ~MatchupStrategies() = default;

    const vector<double>& getEVs() const { return evs_; }

    /** Joint-hand samples not yet consumed by `sampleCompute` (same idea as `Exploitability::nSamplesRemaining`). */
    size_t nSamplesRemaining() const { return seat_hands_random_.size(); }
    size_t nSamplesTotal() const { return n_samples_total_; }
    size_t nSamplesProcessed() const { return n_samples_total_ - nSamplesRemaining(); }

    void sampleCompute(int n_samples = -1, bool mp = false);

    size_t getStrategyMisses() const { return strategy_misses_; }
    size_t getStrategyHits() const { return strategy_hits_; }

    int nPlayers() const { return n_players_; }
private:
    shared_ptr<mc::MixedCardsRoundNode> root_node_;
    shared_ptr<mc::IEquityMap> equity_map_;

    array<uint8_t, 3> flop_cards_;

    unordered_map<int, shared_ptr<StrategyInterface>> player_strategies_;
    unordered_map<int, HandRange> preflop_ranges_;

    vector<pair<double, vector<Hand>>> seat_hands_random_;
    size_t n_samples_total_;

    double prob_mass_of_sampled_;

    int n_players_;

    vector<double> evs_;

    size_t strategy_misses_ = 0;
    size_t strategy_hits_ = 0;
};


class MatchupStrategiesSample {
public:
    MatchupStrategiesSample(
        int n_players,
        const unordered_map<int, shared_ptr<StrategyInterface>>& player_strategies,
        shared_ptr<mc::IEquityMap> equity_map,
        shared_ptr<mc::MixedCardsRoundNode> root_node,
        array<uint8_t, 3> flop_cards,
        vector<Hand> seat_hands
    );

    vector<double> computePlayerEVs() const;

    size_t strategyHits() const { return strategy_hits_; }
    size_t strategyMisses() const { return strategy_misses_; }

private:

    vector<double> dfsEvaluate(const shared_ptr<mc::MixedCardsRoundNode>& node) const;

    int n_players_;
    
    mc::LiveCardsHelper live_cards_helper_;
    vector<Hand> seat_hands_;
    
    vector<Hand> alive_player_hands_;
    vector<int> alive_player_idxs_;

    const unordered_map<int, shared_ptr<StrategyInterface>>& player_strategies_;
    shared_ptr<mc::IEquityMap> equity_map_;
    shared_ptr<mc::MixedCardsRoundNode> root_node_;

    mutable size_t strategy_hits_ = 0;
    mutable size_t strategy_misses_ = 0;

    static const vector<double>& uniformProbs(size_t n);
    static thread_local inline unordered_map<int, vector<double>> uniform_probs_;
};
