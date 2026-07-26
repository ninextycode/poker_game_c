#pragma once

#include "solver/mccfr/cfr_data.h"
#include "solver/hollow_node/hollow_round_node.h"
#include "solver/straregy_key/cards_cluster_key.h"
#include "solver/straregy_key/action_history_key.h"
#include "solver/straregy_key/strategy_key.h"
#include <memory>
#include <variant>
#include <vector>
#include "solver/misc_utils/rng.h"

using namespace std;


enum class RNGType {
    SplitMix64,
    MinstdRand,
    MT19937,
    MT19937_64
};

using RNGVariant = variant<
    rng::SplitMix64,
    rng::MinstdRand,
    rng::MT19937,
    rng::MT19937_64
>;


// TODO: stale outdated class, remove

class HollowMCCFR {
public:
    using SKey = StrategyKey<CardsClusterKey, ActionHistoryKey>;

    HollowMCCFR(
        shared_ptr<HollowActionNode> root_node,
        int n_players,
        shared_ptr<CFRData<SKey>> cfr_regred_data,
        RNGType rng_type = RNGType::SplitMix64
    );

    void run();

private:
    struct NodeData {
        shared_ptr<HollowRoundNode> node;
        double active_player_reach_probability;
        vector<double> children_values;
        vector<double> children_probabilities;
        int parent_index;
        double parent_child_transition_probability;
    };

    static constexpr int NO_PARENT = -1;

    class PlayerMCCFR {
    public:
        PlayerMCCFR(
            shared_ptr<HollowActionNode> root_node,
            int player_idx,
            CFRData<SKey>& cfr_regred_data,
            RNGVariant& rng
        );
        void run();

    private:
        shared_ptr<HollowActionNode> root_node_;
        int player_idx_;
        CFRData<SKey>& cfr_regred_data_;
        RNGVariant& rng_;
        vector<NodeData> nodes_to_visit_stack_;

        void processNode();
        void processTerminalNode();
        void processPlayerNode();
        void processOpponentNode();
        void finalizeNode(double value);
        int sampleAction(const vector<double>& strategy);
    };

    shared_ptr<HollowActionNode> root_node_;
    shared_ptr<CFRData<SKey>> cfr_regred_data_;
    RNGVariant rng_;
    int n_players_;

    static RNGVariant makeRNG(RNGType type);
};