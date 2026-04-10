#include <gtest/gtest.h>

#include "hand_data/card.h"
#include "solver/exec/bet_rules.h"
#include "solver/game_node/round_node.h"
#include "solver/minimal_node/minimal_tree_builder.h"

#include <array>
#include <memory>
#include <vector>

namespace {

constexpr int kSixMaxPlayers = 6;
constexpr double kStartingStackBb = 50.0;

std::vector<int> scriptedPreflopBets(const RoundNode& poker_root) {
    const int bb = poker_root.getRoundView().getBigBlindValue();
    return {3 * bb, -1, -1, -1, -1, 2 * bb};
}

}  // namespace

/**
 * In-process smoke test matching a **fast** `minimal_tree_build_solver_exec` invocation:
 * freeze flop, turn, and river (not just flop) so runout chance nodes collapse and the tree stays
 * small. Example CLI:
 *   minimal_tree_build_solver_exec --hand-bb QsJc --hand-utg AhKd \\
 *     --flop Td9h2c --turn 3d --river 7s
 */
TEST(MinimalTreeBuild, FrozenFullBoardAndHandsBuilds) {
    auto mapper = std::make_shared<ActionIdAsChipsMapper>(makeTwoPlayerPostflopBetRules());
    auto poker_root = std::make_shared<RoundNode>(kStartingStackBb, kSixMaxPlayers, mapper);

    MinimalTreeBuilder::Parameters params;
    params.preflop_ranges_.resize(kSixMaxPlayers);

    HandRange only_bb;
    only_bb.setWeightsByCanonicalPreflop({});
    const uint8_t bb0 = Card::cardStringToIndex("Qs");
    const uint8_t bb1 = Card::cardStringToIndex("Jc");
    only_bb.setWeight(bb0, bb1, 1.0);
    params.preflop_ranges_[1] = std::move(only_bb);
    params.frozen_hand_bb_ = std::array<uint8_t, 2>{bb0, bb1};

    HandRange only_utg;
    only_utg.setWeightsByCanonicalPreflop({});
    const uint8_t utg0 = Card::cardStringToIndex("Ah");
    const uint8_t utg1 = Card::cardStringToIndex("Kd");
    only_utg.setWeight(utg0, utg1, 1.0);
    params.preflop_ranges_[2] = std::move(only_utg);
    params.frozen_hand_utg_ = std::array<uint8_t, 2>{utg0, utg1};

    const uint8_t f0 = Card::cardStringToIndex("Td");
    const uint8_t f1 = Card::cardStringToIndex("9h");
    const uint8_t f2 = Card::cardStringToIndex("2c");
    params.frozen_flop_ = std::array<uint8_t, 3>{f0, f1, f2};
    params.community_cards_[0] = f0;
    params.community_cards_[1] = f1;
    params.community_cards_[2] = f2;

    params.frozen_turn_ = Card::cardStringToIndex("3d");
    params.frozen_river_ = Card::cardStringToIndex("7s");
    params.community_cards_[3] = *params.frozen_turn_;
    params.community_cards_[4] = *params.frozen_river_;

    params.scripted_preflop_stage_bets_ = scriptedPreflopBets(*poker_root);
    params.collapse_inactive_preflop_hole_deals_ = true;

    MinimalTreeBuilder builder;
    std::shared_ptr<MinimalRoundNode> root = builder.build(
        std::static_pointer_cast<const RoundNode>(poker_root),
        params,
        nullptr,
        1
    );

    ASSERT_NE(root, nullptr);
    EXPECT_FALSE(root->isTerminal());
}
