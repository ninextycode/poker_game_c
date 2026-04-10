#include "round_view/round.h"
#include <gtest/gtest.h>

#include "test_utils.h"

// ============================================================================
// Invalid Action Tests
// ============================================================================
class InvalidActionTest : public ::testing::Test {};

// Player attempts to call with insufficient chips (partial call), which is rejected.
TEST_F(InvalidActionTest, PartialCallRejectedThenCorrectCall) {
    Round round({100, 100}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();  // Player 1 posts 1
    view.postBigBlind();    // Player 0 posts 2

    // SB (player 1) raises to 6
    BetResult raise = view.collectBet(5);  // 1 already posted, so 5 more = 6 total
    EXPECT_EQ(raise.bet_type, RAISE);
    EXPECT_EQ(view.getValueToCall(), 6);

    // BB (player 0) tries to call with only 2 chips (needs 4 more to reach 6 total)
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);
    EXPECT_EQ(view.getCurrentPlayerValueToCall(), 4);
    BetResult wrong_call = view.collectBet(2);
    EXPECT_EQ(wrong_call.bet_type, WRONG_VALUE);

    // Game state should be unchanged - still player 0's turn
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);
    EXPECT_EQ(view.getPlayerStackChips(0), 98);  // Only lost 2 for BB

    // BB now calls correctly with 4 chips
    BetResult correct_call = view.collectBet(4);
    EXPECT_EQ(correct_call.bet_type, CALL);
    EXPECT_EQ(view.getPlayerStackChips(0), 94);  // 100 - 2 (BB) - 4 (call)
    ASSERT_TRUE(view.stageFinished());

    dealDeterministicHands(view, 0);
    advanceToShowdownWithDefaultBoard(view);
    view.distributeWinnings();

    std::vector<Pot<>> winning_pots = view.getWinningsPotsChips();
    ASSERT_EQ(winning_pots.size(), 1u);
    EXPECT_EQ(winning_pots[0].amount, 12);
    EXPECT_EQ(winning_pots[0].players, std::vector<int>({0}));

    EXPECT_EQ(view.getPlayerStacks(), std::vector<int>({106, 94}));
}

// Player attempts to raise to an amount between to_call and min_raise_to (invalid raise size).
TEST_F(InvalidActionTest, InvalidRaiseSizeRejectedThenCorrectRaise) {
    Round round({100, 100, 100}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();  // Player 0 posts 1
    view.postBigBlind();    // Player 1 posts 2

    // UTG (player 2) raises to 6, min raise becomes 10 (6 + 4 raise size)
    BetResult open_raise = view.collectBet(6);
    EXPECT_EQ(open_raise.bet_type, RAISE);
    EXPECT_EQ(view.getValueToCall(), 6);
    EXPECT_EQ(view.getMinRaiseTo(), 10);

    // SB (player 0) tries to raise to 8 (invalid - must be at least 10)
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);
    EXPECT_EQ(view.getCurrentPlayerValueToCall(), 5);  // 6 - 1 (already posted SB)
    BetResult wrong_raise = view.collectBet(7);  // 1 + 7 = 8 total (invalid)
    EXPECT_EQ(wrong_raise.bet_type, WRONG_VALUE);

    // Game state unchanged - still player 0's turn
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);
    EXPECT_EQ(view.getPlayerStackChips(0), 99);

    // SB now raises correctly to 10
    BetResult correct_raise = view.collectBet(9);  // 1 + 9 = 10 total
    EXPECT_EQ(correct_raise.bet_type, RAISE);
    EXPECT_EQ(view.getPlayerStackChips(0), 90);
    EXPECT_EQ(view.getValueToCall(), 10);
    EXPECT_EQ(view.getMinRaiseTo(), 14);  // 10 + 4 (raise size from last legal raise)

    BetResult bb_call = view.collectBet(8);
    EXPECT_EQ(bb_call.bet_type, CALL);
    BetResult utg_call = view.collectBet(4);
    EXPECT_EQ(utg_call.bet_type, CALL);
    ASSERT_TRUE(view.stageFinished());

    dealDeterministicHands(view, 0);
    advanceToShowdownWithDefaultBoard(view);
    view.distributeWinnings();

    std::vector<Pot<>> winning_pots = view.getWinningsPotsChips();
    ASSERT_EQ(winning_pots.size(), 1u);
    EXPECT_EQ(winning_pots[0].amount, 30);
    EXPECT_EQ(winning_pots[0].players, std::vector<int>({0}));

    EXPECT_EQ(view.getPlayerStacks(), std::vector<int>({120, 90, 90}));
}

// Player attempts to bet more chips than they have in their stack.
TEST_F(InvalidActionTest, BetExceedsStackRejectedThenCorrectAllin) {
    Round round({15, 100}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();  // Player 1 posts 1
    view.postBigBlind();    // Player 0 posts 2

    // SB (player 1) completes to the big blind
    EXPECT_EQ(view.getCurrentPlayerIdx(), 1);
    BetResult call = view.collectBet(1);
    EXPECT_EQ(call.bet_type, CALL);

    // BB (player 0) checks
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);
    BetResult bb_check = view.collectBet(0);
    EXPECT_EQ(bb_check.bet_type, CHECK);

    // Advance to flop
    view.advanceToFlop(
        Card::cardStringToIndex("Ac"),
        Card::cardStringToIndex("Kd"),
        Card::cardStringToIndex("Qh")
    );
    EXPECT_EQ(view.getCurrentStage(), FLOP);

    // BB (player 0, 13 chips remaining) tries to bet 20 (more than stack)
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);
    EXPECT_EQ(view.getPlayerStackChips(0), 13);
    BetResult wrong_bet = view.collectBet(20);
    EXPECT_EQ(wrong_bet.bet_type, WRONG_VALUE);

    // Game state unchanged
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);
    EXPECT_EQ(view.getPlayerStackChips(0), 13);

    // BB now bets their full stack (all-in for 13)
    BetResult allin_bet = view.collectBet(13);
    EXPECT_EQ(allin_bet.bet_type, ALLIN_BET);
    EXPECT_EQ(view.getPlayerStackChips(0), 0);

    BetResult sb_call = view.collectBet(13);
    EXPECT_EQ(sb_call.bet_type, CALL);
    ASSERT_TRUE(view.stageFinished());

    dealDeterministicHands(view, 0);
    view.advanceToTurn(Card::cardStringToIndex("5s"));
    view.advanceToRiver(Card::cardStringToIndex("7c"));
    view.advanceToShowdown();
    view.distributeWinnings();

    std::vector<Pot<>> winning_pots = view.getWinningsPotsChips();
    ASSERT_EQ(winning_pots.size(), 1u);
    EXPECT_EQ(winning_pots[0].amount, 30);
    EXPECT_EQ(winning_pots[0].players, std::vector<int>({0}));

    EXPECT_EQ(view.getPlayerStacks(), std::vector<int>({30, 85}));
}

// Multiple consecutive wrong bets followed by correct action.
TEST_F(InvalidActionTest, MultipleWrongBetsThenCorrectCall) {
    Round round({100, 100, 100}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();  // Player 0 posts 1
    view.postBigBlind();    // Player 1 posts 2

    // UTG (player 2) raises to 8
    BetResult raise = view.collectBet(8);
    EXPECT_EQ(raise.bet_type, RAISE);
    EXPECT_EQ(view.getValueToCall(), 8);
    EXPECT_EQ(view.getMinRaiseTo(), 14);  // 8 + 6 (raise of 6 over BB of 2)

    // SB (player 0) is next - tries to check (0 chips when facing 8)
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);
    BetResult wrong_check = view.collectBet(0);
    EXPECT_EQ(wrong_check.bet_type, WRONG_VALUE);

    // Still player 0's turn, tries an invalid raise to 10 (needs at least 14)
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);
    BetResult wrong_raise = view.collectBet(9);  // 1 (SB) + 9 = 10 total
    EXPECT_EQ(wrong_raise.bet_type, WRONG_VALUE);

    // Still player 0's turn, now makes correct call
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);
    EXPECT_EQ(view.getPlayerStackChips(0), 99);  // Only 1 deducted for SB
    BetResult correct_call = view.collectBet(7);  // 1 + 7 = 8 total (matches to_call)
    EXPECT_EQ(correct_call.bet_type, CALL);
    EXPECT_EQ(view.getPlayerStackChips(0), 92);

    BetResult bb_call = view.collectBet(6);
    EXPECT_EQ(bb_call.bet_type, CALL);
    ASSERT_TRUE(view.stageFinished());

    dealDeterministicHands(view, 0);
    advanceToShowdownWithDefaultBoard(view);
    view.distributeWinnings();

    std::vector<Pot<>> winning_pots = view.getWinningsPotsChips();
    ASSERT_EQ(winning_pots.size(), 1u);
    EXPECT_EQ(winning_pots[0].amount, 24);
    EXPECT_EQ(winning_pots[0].players, std::vector<int>({0}));

    EXPECT_EQ(view.getPlayerStacks(), std::vector<int>({116, 92, 92}));
}

// Negative amounts other than -1 (fold) should be rejected.
TEST_F(InvalidActionTest, NegativeBetAmountOtherThanFoldIsRejected) {
    Round round({100, 100}, 1, 2);
    RoundView& view = round.view();

    EXPECT_TRUE(view.needSmallBlind());
    EXPECT_EQ(view.getCurrentPlayerIdx(), 1);

    BetResult bad = view.collectBet(-2);
    EXPECT_EQ(bad.bet_type, WRONG_VALUE);
    EXPECT_TRUE(view.needSmallBlind());
    EXPECT_EQ(view.getCurrentPlayerIdx(), 1);
    EXPECT_EQ(view.getPlayerStackChips(1), 100);
}

// Overcall (paying more than to_call but not enough for a legal raise) should be rejected.
TEST_F(InvalidActionTest, OvercallRejectedThenCorrectCall) {
    Round round({100, 100, 100}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();  // SB=0 posts 1
    view.postBigBlind();    // BB=1 posts 2

    // UTG (player 2) raises to 10
    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);
    BetResult open_raise = view.collectBet(10);
    EXPECT_EQ(open_raise.bet_type, RAISE);
    EXPECT_EQ(view.getValueToCall(), 10);
    EXPECT_EQ(view.getMinRaiseTo(), 18); // 10 + (10-2)

    // SB tries to "call 12 total" (invalid)
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);
    EXPECT_EQ(view.getCurrentPlayerValueToCall(), 9); // 10 - SB(1)
    BetResult overcall = view.collectBet(11);          // SB(1) + 11 = 12 total
    EXPECT_EQ(overcall.bet_type, WRONG_VALUE);

    // State unchanged
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);
    EXPECT_EQ(view.getPlayerStackChips(0), 99);
    EXPECT_EQ(view.getCurrentPlayerValueToCall(), 9);

    // SB calls correctly
    BetResult sb_call = view.collectBet(9);
    EXPECT_EQ(sb_call.bet_type, CALL);

    // BB calls
    BetResult bb_call = view.collectBet(8);
    EXPECT_EQ(bb_call.bet_type, CALL);
    ASSERT_TRUE(view.stageFinished());

    dealDeterministicHandsAAFirst(view); // p0 has AA
    advanceToShowdownWithDefaultBoard(view);
    view.distributeWinnings();

    auto stacks = view.getPlayerStacks();
    EXPECT_EQ(stacks, std::vector<int>({120, 90, 90}));
    EXPECT_EQ(sumStacks(stacks), 300);
}

// If betting is not reopened and onlyCallOrFold() is true, any raise attempt should be rejected.
TEST_F(InvalidActionTest, RaiseAttemptWhenOnlyCallOrFoldIsRejected) {
    Round round({150, 500, 500}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();
    view.postBigBlind();

    // Player 2 opens to 100
    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);
    EXPECT_EQ(view.collectBet(100).bet_type, RAISE);

    // SB all-in to 150 total (short raise, does not reopen)
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);
    EXPECT_EQ(view.collectBet(149).bet_type, ALLIN_RAISE);

    // BB calls to 150
    EXPECT_EQ(view.getCurrentPlayerIdx(), 1);
    EXPECT_EQ(view.collectBet(148).bet_type, CALL);

    // Back to initial raiser: only call-or-fold for 50
    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);
    EXPECT_TRUE(view.onlyCallOrFold());
    EXPECT_EQ(view.getCurrentPlayerValueToCall(), 50);

    int stack_before = view.getPlayerStackChips(2);
    BetResult bad_raise = view.collectBet(100);
    EXPECT_EQ(bad_raise.bet_type, WRONG_VALUE);
    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);
    EXPECT_EQ(view.getPlayerStackChips(2), stack_before);

    EXPECT_EQ(view.collectBet(50).bet_type, CALL);
    ASSERT_TRUE(view.stageFinished());
}

TEST_F(InvalidActionTest, PlayerWithZeroStackCannotAct) {
    EXPECT_THROW(
        Round round({0, 100, 100}, 1, 2),
        std::invalid_argument
    );
}

// calling calculateWinnings() twice 
TEST_F(InvalidActionTest, CalculateWinningsTwiceThrows) {
    Round round({10, 10}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();  // Player 1 posts 1
    view.postBigBlind();    // Player 0 posts 2

    int current_player = view.getCurrentPlayerIdx();
    EXPECT_EQ(view.collectBet(-1).bet_type, FOLD);
    EXPECT_TRUE(view.hasPlayerFolded(current_player));
    EXPECT_TRUE(view.roundFinished());

    view.distributeWinnings();
    vector<int> stacks_after_first = view.getPlayerStacks();
    vector<Pot<>> pots_after_first = view.getWinningsPotsChips();
    ASSERT_EQ(pots_after_first.size(), 2);
    EXPECT_EQ(pots_after_first[0].amount, 2);
    EXPECT_EQ(pots_after_first[0].players, vector<int>({0}));
    EXPECT_EQ(pots_after_first[1].amount, 1);
    EXPECT_EQ(pots_after_first[1].players, vector<int>({0}));
    
    EXPECT_EQ(stacks_after_first, vector<int>({11, 9}));
    EXPECT_THROW(view.distributeWinnings(), std::logic_error);
}

TEST_F(InvalidActionTest, CannotAdvanceStageWhenActionPending) {
    Round round({100, 100}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();
    view.postBigBlind();

    // Action is pending (SB needs to act)
    EXPECT_FALSE(view.stageFinished());
}

TEST_F(InvalidActionTest, StageFinishedOnlyWhenAllActionsComplete) {
    Round round({100, 100, 100}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();
    EXPECT_FALSE(view.stageFinished());

    view.postBigBlind();
    EXPECT_FALSE(view.stageFinished());

    view.collectBet(2);  // Player 2 calls
    EXPECT_FALSE(view.stageFinished());

    view.collectBet(1);  // Player 0 completes
    EXPECT_FALSE(view.stageFinished());

    view.collectBet(0);  // Player 1 checks
    ASSERT_TRUE(view.stageFinished());
}

TEST_F(InvalidActionTest, RoundFinishedOnlyWhenOnlyOnePlayerRemains) {
    Round round({100, 100, 100}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();
    view.postBigBlind();

    EXPECT_FALSE(view.roundFinished());

    view.collectBet(10);  // Player 2 raises
    EXPECT_FALSE(view.roundFinished());

    view.collectBet(-1);  // Player 0 folds
    EXPECT_FALSE(view.roundFinished());

    view.collectBet(-1);  // Player 1 folds
    EXPECT_TRUE(view.roundFinished());
}

TEST_F(InvalidActionTest, ExactStackMatchesCallAmount) {
    Round round({50, 100, 100}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();
    view.postBigBlind();

    // Player 2 raises to 50
    view.collectBet(50);

    // Player 0 has exactly 49 remaining (50 - 1 SB)
    EXPECT_EQ(view.getPlayerStackChips(0), 49);

    // Calling for 49 should exactly match and be all-in
    BetResult call = view.collectBet(49);
    EXPECT_TRUE(call.bet_type == ALLIN_CALL || call.bet_type == CALL);
    EXPECT_EQ(view.getPlayerStackChips(0), 0);
}

TEST_F(InvalidActionTest, MinimumPossibleRaiseAccepted) {
    Round round({100, 100, 100}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();
    view.postBigBlind();

    // Min raise is 4 (2*BB)
    int min_raise = view.getMinRaiseTo();
    EXPECT_EQ(min_raise, 4);

    // Raise to exactly min
    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);
    BetResult raise = view.collectBet(min_raise);
    EXPECT_EQ(raise.bet_type, RAISE);
}

TEST_F(InvalidActionTest, OneLessThanMinRaiseRejected) {
    Round round({100, 100, 100}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();
    view.postBigBlind();

    int min_raise = view.getMinRaiseTo();
    EXPECT_EQ(min_raise, 4);

    // Try to raise to min - 1
    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);
    BetResult bad_raise = view.collectBet(min_raise - 1);
    EXPECT_EQ(bad_raise.bet_type, WRONG_VALUE);

    // State should be unchanged
    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);
}

TEST_F(InvalidActionTest, MaximumRaiseToEntireStack) {
    Round round({100, 100, 100}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();
    view.postBigBlind();

    // Player 2 raises to entire stack
    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);
    BetResult max_raise = view.collectBet(100);
    EXPECT_EQ(max_raise.bet_type, ALLIN_RAISE);
    EXPECT_EQ(view.getPlayerStackChips(2), 0);
}

TEST_F(InvalidActionTest, OneChipShortOfCall) {
    Round round({100, 100, 100}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();
    view.postBigBlind();

    view.collectBet(10);  // Player 2 raises to 10

    // Player 0 tries to call with 1 chip short
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);
    EXPECT_EQ(view.getCurrentPlayerValueToCall(), 9);

    BetResult short_call = view.collectBet(8);
    EXPECT_EQ(short_call.bet_type, WRONG_VALUE);
}

TEST_F(InvalidActionTest, OneChipOverCall) {
    Round round({100, 100, 100}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();
    view.postBigBlind();

    view.collectBet(10);  // Player 2 raises to 10

    // Player 0 tries to put in 1 chip more than call (but less than min raise)
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);
    EXPECT_EQ(view.getCurrentPlayerValueToCall(), 9);

    BetResult over_call = view.collectBet(10);  // 1 + 10 = 11 total
    EXPECT_EQ(over_call.bet_type, WRONG_VALUE);
}
