#pragma once

#include "solver/game_node/round_node.h"
#include "solver/hollow_node/progress.h"
#include "solver/mixed_cards_node/mixed_cards_round_node.h"

#include <cstdint>
#include <memory>
#include <vector>

using namespace std;


namespace mixed_cards {

class TreeBuilder {
public:
    TreeBuilder() = default;

    shared_ptr<MixedCardsRoundNode> build(
        int n_alive_players,
        shared_ptr<const RoundNode> root_node,
        ProgressCallback progress_callback = nullptr,
        uint64_t progress_callback_freq = 1
    );

    const TreeBuildProgress& getProgress() const { return progress_; }

private:
    ProgressCallback progress_callback_;
    uint64_t progress_callback_freq_{1};
    TreeBuildProgress progress_;

    void reportProgressIfNeeded(bool force = false);

    void recordVisitRoundNode();
    void recordBuiltTerminal();
    void recordBuiltDecisionNode();
    void recordBuiltChanceNode();

    shared_ptr<MixedCardsRoundNode> makeTerminalNode(
        const RoundView& rv,
        uint8_t turn_live_index = Card::NOT_SET,
        uint8_t river_live_index = Card::NOT_SET
    );

    shared_ptr<MixedCardsRoundNode> makeDecisionNode(
        const RoundView& rv,
        uint8_t turn_live_index = Card::NOT_SET,
        uint8_t river_live_index = Card::NOT_SET
    );

    shared_ptr<MixedCardsRoundNode> makeChanceNode(
        uint8_t turn_live_index = Card::NOT_SET,
        uint8_t river_live_index = Card::NOT_SET
    );

    shared_ptr<MixedCardsRoundNode> makeMixedCardsNode(
        shared_ptr<const RoundNode> round_node,
        uint8_t turn_live_index = Card::NOT_SET,
        uint8_t river_live_index = Card::NOT_SET
    );

    struct PendingNode {
        shared_ptr<const RoundNode> round_node;
        shared_ptr<MixedCardsRoundNode> mixed_cards_round_node;
        vector<int> legal_actions;
        vector<shared_ptr<MixedCardsRoundNode>> completed_children;
        uint8_t turn_live_idx = Card::NOT_SET;
        uint8_t river_live_idx = Card::NOT_SET;
    };

    vector<PendingNode> pending_nodes_stack_;
};

}  // namespace mixed_cards
