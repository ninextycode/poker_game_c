#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <deque>
#include <memory>
#include <unordered_map>
#include <variant>
#include <vector>

#include "solver/compute_tree/weighted_sum_tree.h"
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

    size_t getStrategyMisses() const { return strategy_misses_.load(); }
    size_t getStrategyHits() const { return strategy_hits_.load(); }

    int nPlayers() const { return n_players_; }
private:
    bool computed_;

    mc::LiveCardsHelper live_cards_helper_;

    shared_ptr<mc::DecisionNode> root_node_;
    shared_ptr<mc::IEquityMap> equity_map_;
     
    array<uint8_t, 3> flop_cards_;

    unordered_map<int, shared_ptr<StrategyInterface>> player_strategies_;
    unordered_map<int, HandRange> preflop_ranges_;
    JointHandRange root_range_;

    int n_players_;

    vector<double> evs_;

    mutable atomic<size_t> strategy_misses_{0};
    mutable atomic<size_t> strategy_hits_{0};

    struct HandActionProbabilities {
        vector<double> p_hands;
        vector<double> p_actions;
        // outer vector is for actions, inner vector is for hands
        vector<vector<double>> p_actions_given_hands;  
    };

    HandActionProbabilities computeHandActionProbabilities(
        const shared_ptr<mc::DecisionNode>& decision_node,
        const JointHandRange& players_range
    ) const;

    vector<double> dfsEvaluate(
        const shared_ptr<mc::MixedCardsRoundNode>& node,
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

    vector<double> computeEV_Terminal(
        shared_ptr<mc::TerminalNode> node,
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


    struct ComputeInput {
        shared_ptr<mc::MixedCardsRoundNode> node;
        JointHandRange range;
    };

    struct BfsComputeData {
        shared_ptr<WeightedSumNodeVector> compute_root;
        // how to create new compute nodes
        deque<ComputeInput> compute_to_process;
        // where compute input corresponds to
        deque<shared_ptr<WeightedSumNodeVector>> pending_compute_nodes;
    };

    vector<double> mpEvaluate(
        const shared_ptr<mc::MixedCardsRoundNode>& node,
        const JointHandRange& players_range
    ) const;

    BfsComputeData buildComputeTree(
        const shared_ptr<mc::MixedCardsRoundNode>& node,
        const JointHandRange& players_range,
        size_t nodes_to_eval_target
    ) const;

    void traverseBfs_Decision(
        shared_ptr<WeightedSumNodeVector> compute_tree_node,
        shared_ptr<mc::DecisionNode> decision_node,
        const JointHandRange& players_range,
        BfsComputeData& bfs_compute_data
    ) const;

    void traverseBfs_Chance(
        shared_ptr<WeightedSumNodeVector> compute_tree_node,
        shared_ptr<mc::ChanceNode> chance_node,
        const JointHandRange& players_range,
        BfsComputeData& bfs_compute_data
    ) const;
};
