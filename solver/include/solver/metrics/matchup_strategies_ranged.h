#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

#include "solver/metrics/strategy_interface.h"
#include "solver/mixed_cards_node/mc_range_cards_data.h"
#include "solver/mixed_cards_node/mixed_cards_round_node.h"
#include "solver/round_cards/hand_range.h"
#include "solver/round_cards/joint_hand_range.h"


using namespace std;
namespace mc = mixed_cards;


/** Preflop joint sampling + batched parallel evaluation (same role as `Exploitability`). */
class MatchupStrategiesRanged {
public:
    MatchupStrategiesRanged(
        int n_players,
        unordered_map<int, shared_ptr<StrategyInterface>> player_strategies,
        shared_ptr<mc::MixedCardsRoundNode> root_node,
        unordered_map<int, HandRange> preflop_ranges,
        array<uint8_t, 3> flop_cards,
        shared_ptr<mc::IEquityMap> equity_map = nullptr
    );

    ~MatchupStrategiesRanged() = default;

    const vector<double>& getEVs() const { return evs_; }

    void compute(bool mp = false);

    size_t getStrategyMisses() const { return strategy_misses_; }
    size_t getStrategyHits() const { return strategy_hits_; }

    int nPlayers() const { return n_players_; }
private:
    bool computed_;

    mc::LiveCardsHelper live_cards_helper_;

    shared_ptr<mc::MixedCardsRoundNode> root_node_;
    shared_ptr<mc::IEquityMap> equity_map_;
     
    array<uint8_t, 3> flop_cards_;

    unordered_map<int, shared_ptr<StrategyInterface>> player_strategies_;
    unordered_map<int, HandRange> preflop_ranges_;
    JointHandRange root_range_;

    int n_players_;

    vector<double> evs_;

    mutable size_t strategy_misses_ = 0;
    mutable size_t strategy_hits_ = 0;

    vector<shared_ptr<mc::MixedCardsRoundNode>> mp_nodes_;
    vector<vector<double>> mp_results_;
 
    vector<double> dfsEvaluate(
        const shared_ptr<mc::MixedCardsRoundNode>& node,
        const JointHandRange& players_range
    ) const;

    vector<double> computeEV(
        shared_ptr<mc::MixedCardsRoundNode> node,
        const JointHandRange& players_range
    ) const;

    vector<double> computeEV_Chance(
        shared_ptr<mc::ChanceNode> node,
        const JointHandRange& players_range
    ) const;

    vector<double> computeEV_Decision(
        shared_ptr<mc::DecisionNode> node,
        const JointHandRange& players_range
    ) const;

    vector<double> computeEV_Fold(
        shared_ptr<mc::TerminalNodeFold> node,
        const JointHandRange& players_range
    ) const;

    vector<double> computeEV_Equity(
        shared_ptr<mc::TerminalNodeEquity> node,
        const JointHandRange& players_range
    ) const;
};
