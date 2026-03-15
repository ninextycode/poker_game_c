#include "solver/hollow_mccfr.h"

HollowMCCFR::HollowMCCFR(
    shared_ptr<HollowRoundNode> root_node,
    shared_ptr<CFRData<ISKey>> cfr_regred_data
) :
    root_node_(root_node),
    cfr_regred_data_(cfr_regred_data)
{
}

void HollowMCCFR::run() {
    runForPlayer(0);
}


void HollowMCCFR::runForPlayer(int player_idx) {

    double pi_current_player = 1.0;
    double pi_opponents = 1.0;
    double pi_chance = 1.0;

    struct NodeData {
        shared_ptr<HollowRoundNode> node;
        double pi_current_player;
        double pi_opponents;
        double pi_chance;
    };

    vector<NodeData> nodes_to_visit;

    nodes_to_visit.push_back({root_node_, pi_current_player, pi_opponents, pi_chance});

    while (!nodes_to_visit.empty()) {
        auto node_data = nodes_to_visit.back();
        nodes_to_visit.pop_back();

        auto node = node_data.node;

        if (node->isTerminal()) {
            continue;
        } else {
            shared_ptr<HollowActionNode> decision_node = \
                static_pointer_cast<HollowActionNode>(node);
            
            int node_player_idx = decision_node->getCurrentPlayer();
            ISKey node_key = decision_node->getInfoSetKey();

            if (node_player_idx == player_idx) {
                pi_current_player = node_data.pi_current_player;
                pi_opponents = node_data.pi_opponents;
                pi_chance = node_data.pi_chance;
            } else {
                pi_opponents = node_data.pi_opponents;
                pi_chance = node_data.pi_chance;
            }
        }
    }
}