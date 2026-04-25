#pragma once

#include "solver/game_node/round_node.h"
#include "solver/hollow_node/progress.h"
#include "solver/mixed_cards_node/mc_cards_data.h"
#include "solver/mixed_cards_node/mixed_cards_round_node.h"

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

using namespace std;


namespace mixed_cards {

class TreeBuilder {
public:
    TreeBuilder() = default;

    shared_ptr<MixedCardsRoundNode> build(
        shared_ptr<const RoundNode> root_node,
        shared_ptr<CardsData> cards_data,
        ProgressCallback progress_callback = nullptr,
        uint64_t progress_callback_freq = 1
    );

    const TreeBuildProgress& getProgress() const { return progress_; }

private:
    shared_ptr<CardsData> cards_data_;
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

    shared_ptr<MixedCardsRoundNode> makeChanceNode();

    shared_ptr<MixedCardsRoundNode> makeMixedCardsNode(
        shared_ptr<const RoundNode> round_node,
        uint8_t turn_live_index = Card::NOT_SET,
        uint8_t river_live_index = Card::NOT_SET
    );

    struct ExpandWork {
        shared_ptr<const RoundNode> node;
        uint8_t turn_live = Card::NOT_SET;
        uint8_t river_live = Card::NOT_SET;
    };

    struct PendingNode {
        shared_ptr<const RoundNode> round_node;
        shared_ptr<MixedCardsRoundNode> mixed_cards_round_node;
        vector<int> legal_actions;
        vector<shared_ptr<MixedCardsRoundNode>> completed_children;
        uint8_t turn_live_idx = Card::NOT_SET;
        uint8_t river_live_idx = Card::NOT_SET;
    };

    vector<PendingNode> pending_nodes_stack_;

    static uint8_t riverLiveIndexForCard(
        const CardsData& cards_data,
        uint8_t turn_live_index,
        int river_card
    );

    static uint8_t turnLiveIndexForCard(const CardsData& cards_data, int turn_card);

    static optional<int> findDealHandActionForHole(
        const vector<int>& legal_actions,
        uint8_t c0,
        uint8_t c1
    );

    static int encodeDealHandAction(uint8_t card_a, uint8_t card_b);

    static optional<int> findFlopActionForCards(
        const vector<int>& legal_actions,
        uint8_t c0,
        uint8_t c1,
        uint8_t c2
    );

    static array<uint8_t, 3> decodeFlopActionToSortedTriple(int action_id);
};

}  // namespace mixed_cards
