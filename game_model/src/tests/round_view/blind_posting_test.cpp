#include "hand_data/bet_type.h"
#include "hand_data/stage.h"
#include "round_view/round.h"
#include <gtest/gtest.h>

#include "test_utils.h"

// ============================================================================
// Blind Posting Tests
// ============================================================================
class BlindPostingTest : public ::testing::Test {};

// Player attempts to post small blind with wrong amount, then posts correctly.
TEST_F(BlindPostingTest, WrongSmallBlindAmountRejectedThenCorrect) {
    Round round({100, 100}, 1, 2);
    RoundView& view = round.view();

    EXPECT_TRUE(view.needSmallBlind());
    EXPECT_EQ(view.getCurrentPlayerIdx(), 1);

    // Player 1 tries to post 3 as small blind (should be 1)
    BetResult wrong_sb = view.collectBet(3);
    EXPECT_EQ(wrong_sb.bet_type, WRONG_VALUE);

    // State unchanged - still need small blind
    EXPECT_TRUE(view.needSmallBlind());
    EXPECT_EQ(view.getCurrentPlayerIdx(), 1);
    EXPECT_EQ(view.getPlayerStackChips(1), 100);

    // Post correct small blind amount
    BetResult correct_sb = view.collectBet(1);
    EXPECT_EQ(correct_sb.bet_type, SMALL_BLIND);
    EXPECT_FALSE(view.needSmallBlind());
    EXPECT_EQ(view.getPlayerStackChips(1), 99);

    BetResult bb = view.collectBet(2);
    EXPECT_EQ(bb.bet_type, BIG_BLIND);

    BetResult sb_call = view.collectBet(1);
    EXPECT_EQ(sb_call.bet_type, CALL);

    BetResult bb_check = view.collectBet(0);
    EXPECT_EQ(bb_check.bet_type, CHECK);
    ASSERT_TRUE(view.stageFinished());

    dealDeterministicHands(view, 1);
    advanceToShowdownWithDefaultBoard(view);
    view.distributeWinnings();

    vector<Pot<>> winning_pots = view.getWinningsPotsChips();
    ASSERT_EQ(winning_pots.size(), 1u);
    EXPECT_EQ(winning_pots[0].amount, 4);
    EXPECT_EQ(winning_pots[0].players, vector<int>({1}));

    EXPECT_EQ(view.getPlayerStacks(), vector<int>({98, 102}));
}

// Player attempts to post big blind with wrong amount, then posts correctly.
TEST_F(BlindPostingTest, WrongBigBlindAmountRejectedThenCorrect) {
    Round round({100, 100}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();  // Correct SB of 1
    EXPECT_TRUE(view.needBigBlind());
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);

    // Player 0 tries to post 5 as big blind (should be 2)
    BetResult wrong_bb = view.collectBet(5);
    EXPECT_EQ(wrong_bb.bet_type, WRONG_VALUE);

    // State unchanged - still need big blind
    EXPECT_TRUE(view.needBigBlind());
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);
    EXPECT_EQ(view.getPlayerStackChips(0), 100);

    // Post correct big blind amount
    BetResult correct_bb = view.collectBet(2);
    EXPECT_EQ(correct_bb.bet_type, BIG_BLIND);
    EXPECT_FALSE(view.needBigBlind());
    EXPECT_EQ(view.getPlayerStackChips(0), 98);

    BetResult sb_call = view.collectBet(1);
    EXPECT_EQ(sb_call.bet_type, CALL);

    BetResult bb_check = view.collectBet(0);
    EXPECT_EQ(bb_check.bet_type, CHECK);
    ASSERT_TRUE(view.stageFinished());

    dealDeterministicHands(view, 0);
    advanceToShowdownWithDefaultBoard(view);
    view.distributeWinnings();

    vector<Pot<>> winning_pots = view.getWinningsPotsChips();
    ASSERT_EQ(winning_pots.size(), 1u);
    EXPECT_EQ(winning_pots[0].amount, 4);
    EXPECT_EQ(winning_pots[0].players, vector<int>({0}));

    EXPECT_EQ(view.getPlayerStacks(), vector<int>({102, 98}));
}

// Convenience API: postBlinds() posts SB then BB and advances action to first player to act.
TEST_F(BlindPostingTest, PostBlindsConvenienceMatchesExpectedState) {
    Round round({10, 10, 10}, 1, 2);
    RoundView& view = round.view();

    EXPECT_TRUE(view.needSmallBlind());
    EXPECT_TRUE(view.needBigBlind());
    EXPECT_FALSE(view.blindsPosted());

    view.postBlinds();

    EXPECT_FALSE(view.needSmallBlind());
    EXPECT_FALSE(view.needBigBlind());
    EXPECT_TRUE(view.blindsPosted());

    // 3-handed convention used by your other tests: SB=0, BB=1, first action=2
    EXPECT_EQ(view.getPlayerStackChips(0), 9);
    EXPECT_EQ(view.getPlayerStackChips(1), 8);
    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);
    EXPECT_EQ(view.getValueToCall(), 2);
    EXPECT_EQ(view.getMinRaiseTo(), 4);
}


TEST_F(BlindPostingTest, ForcedAllInSmallBlindCreatesSidePot) {
    Round round({1, 100, 100}, 1, 2);
    RoundView& view = round.view();

    BetResult sb = view.postSmallBlind();  // Player 0 posts 1
    EXPECT_NE(sb.bet_type, SMALL_BLIND) << "Player 0 should be forced all-in";
    EXPECT_EQ(sb.bet_type, SMALL_BLIND_ALLIN) << "Player 0 should be forced all-in";
    EXPECT_EQ(view.getPlayerStackChips(0), 0);

    // Player 1 has exactly 2 chips - posting BB forces all-in
    view.postBigBlind();

    // Player 2 calls
    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);
    BetResult call = view.collectBet(2);
    EXPECT_EQ(call.bet_type, CALL);

    // Back to BB who needs to check
    EXPECT_EQ(view.getCurrentPlayerIdx(), 1);
    BetResult bb_check = view.collectBet(0);
    EXPECT_EQ(bb_check.bet_type, CHECK);

    ASSERT_TRUE(view.stageFinished());
    
    vector<Pot<>> pots = view.getPotsChips();
    ASSERT_EQ(pots.size(), 2);
    EXPECT_EQ(pots[0].amount, 3);
    EXPECT_EQ(pots[0].players, vector<int>({0, 1, 2}));
    EXPECT_EQ(pots[1].amount, 2);
    EXPECT_EQ(pots[1].players, vector<int>({1, 2}));

    dealDeterministicHands(view, 0);
    advanceToShowdownWithDefaultBoard(view);
    view.distributeWinnings();

    // BB (player 1) should win 6 chips
    EXPECT_EQ(view.getPlayerStacks(), vector<int>({3, 100, 98}));
}


TEST_F(BlindPostingTest, ForcedAllInBigBlindCreatesSidePot) {
    Round round({100, 2, 100}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();  // Player 0 posts 1

    // Player 1 has exactly 2 chips - posting BB forces all-in
    BetResult bb = view.postBigBlind();
    EXPECT_NE(bb.bet_type, BIG_BLIND) << "Player 1 should be forced all-in";
    EXPECT_EQ(bb.bet_type, BIG_BLIND_ALLIN) << "Player 1 should be forced all-in";
    EXPECT_EQ(view.getPlayerStackChips(1), 0);

    // Player 2 raises to 4
    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);
    BetResult raise = view.collectBet(4);
    EXPECT_EQ(raise.bet_type, RAISE);
    
    // Back to SB who needs to call
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);
    BetResult sb_call = view.collectBet(3);
    EXPECT_EQ(sb_call.bet_type, CALL);

    ASSERT_TRUE(view.stageFinished());

    vector<Pot<>> pots = view.getPotsChips();
    ASSERT_EQ(pots.size(), 2);
    EXPECT_EQ(pots[0].amount, 6);
    EXPECT_EQ(pots[0].players, vector<int>({0, 1, 2}));
    EXPECT_EQ(pots[1].amount, 4);
    EXPECT_EQ(pots[1].players, vector<int>({0, 2}));
    
    dealDeterministicHands(view, 1);
    advanceToShowdownWithDefaultBoard(view);
    view.distributeWinnings();

    // BB (player 1) should win 6 chips
    EXPECT_EQ(view.getPlayerStacks(), vector<int>({100, 6, 96}));
}


TEST_F(BlindPostingTest, ForcedAllInBigBlindNoSidePot) {
    Round round({100, 2, 100}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();  // Player 0 posts 1

    // Player 1 has exactly 2 chips - posting BB forces all-in
    BetResult bb = view.postBigBlind();
    EXPECT_NE(bb.bet_type, BIG_BLIND) << "Player 1 should be forced all-in";
    EXPECT_EQ(bb.bet_type, BIG_BLIND_ALLIN) << "Player 1 should be forced all-in";
    EXPECT_EQ(view.getPlayerStackChips(1), 0);

    // Player 2 raises to 4
    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);
    BetResult call = view.collectBet(2);
    EXPECT_EQ(call.bet_type, CALL);
    
    // Back to SB who needs to complete
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);
    BetResult sb_call = view.collectBet(1);
    EXPECT_EQ(sb_call.bet_type, CALL);

    ASSERT_TRUE(view.stageFinished());

    vector<Pot<>> pots = view.getPotsChips();
    ASSERT_EQ(pots.size(), 1);
    EXPECT_EQ(pots[0].amount, 6);
    EXPECT_EQ(pots[0].players, vector<int>({0, 1, 2}));
    
    dealDeterministicHands(view, 1);
    advanceToShowdownWithDefaultBoard(view);
    view.distributeWinnings();

    // BB (player 1) should win 6 chips
    EXPECT_EQ(view.getPlayerStacks(), vector<int>({98, 6, 98}));
}



TEST_F(BlindPostingTest, ForcedAllInSmallBlindBigBlindCreatesSidePot) {
    Round round({1, 2, 100}, 1, 2);
    RoundView& view = round.view();

    BetResult sb = view.postSmallBlind();  // Player 0 posts 1
    EXPECT_NE(sb.bet_type, SMALL_BLIND) << "Player 0 should be forced all-in";
    EXPECT_EQ(sb.bet_type, SMALL_BLIND_ALLIN) << "Player 0 should be forced all-in";
    EXPECT_EQ(view.getPlayerStackChips(0), 0);

    // Player 1 has exactly 2 chips - posting BB forces all-in
    BetResult bb = view.postBigBlind();
    EXPECT_NE(bb.bet_type, BIG_BLIND) << "Player 1 should be forced all-in";
    EXPECT_EQ(bb.bet_type, BIG_BLIND_ALLIN) << "Player 1 should be forced all-in";
    EXPECT_EQ(view.getPlayerStackChips(1), 0);

    // Player 2 calls
    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);
    BetResult call = view.collectBet(2);
    EXPECT_EQ(call.bet_type, CALL);

    ASSERT_TRUE(view.stageFinished());

    vector<Pot<>> pots = view.getPotsChips();
    ASSERT_EQ(pots.size(), 2);
    EXPECT_EQ(pots[0].amount, 3);
    EXPECT_EQ(pots[0].players, vector<int>({0, 1, 2}));
    EXPECT_EQ(pots[1].amount, 2);
    EXPECT_EQ(pots[1].players, vector<int>({1, 2}));

    dealDeterministicHands(view, 0);
    advanceToShowdownWithDefaultBoard(view);
    view.distributeWinnings();

    // BB (player 1) should win 6 chips
    EXPECT_EQ(view.getPlayerStacks(), vector<int>({3, 2, 98}));
}

TEST_F(BlindPostingTest, ForcedAllInSmallBlindBigBlindHeadsUp) {
    Round round({2, 1}, 1, 2);
    RoundView& view = round.view();

    BetResult sb = view.postSmallBlind();  // Player 1 posts 1
    EXPECT_NE(sb.bet_type, SMALL_BLIND) << "Player 1 should be forced all-in";
    EXPECT_EQ(sb.bet_type, SMALL_BLIND_ALLIN) << "Player 1 should be forced all-in";
    EXPECT_EQ(view.getPlayerStackChips(1), 0);

    // Player 0 has exactly 2 chips - posting BB forces all-in
    BetResult bb = view.postBigBlind();
    EXPECT_NE(bb.bet_type, BIG_BLIND) << "Player 1 should be forced all-in";
    EXPECT_EQ(bb.bet_type, BIG_BLIND_ALLIN) << "Player 1 should be forced all-in";
    EXPECT_EQ(view.getPlayerStackChips(0), 0);

    ASSERT_TRUE(view.stageFinished());

    vector<Pot<>> pots = view.getPotsChips();
    ASSERT_EQ(pots.size(), 2);
    EXPECT_EQ(pots[0].amount, 2);
    EXPECT_EQ(pots[0].players, vector<int>({0, 1}));
    EXPECT_EQ(pots[1].amount, 1);
    EXPECT_EQ(pots[1].players, vector<int>({0}));

    dealDeterministicHands(view, 0);
    advanceToShowdownWithDefaultBoard(view);
    view.distributeWinnings();

    // BB (player 0) should win 3 chips
    EXPECT_EQ(view.getPlayerStacks(), vector<int>({3, 0}));
}

TEST_F(BlindPostingTest, VoluntaryHistoryExcludesBlindPosts) {
    Round round({100, 100}, 1, 2);
    RoundView& view = round.view();
    view.postSmallBlind();
    view.postBigBlind();
    view.collectBet(1);
    view.collectBet(0);
    ASSERT_TRUE(view.stageFinished());

    const auto& vol = view.getVoluntaryActionHistory()[PREFLOP];
    ASSERT_EQ(vol.size(), 2u);
    EXPECT_EQ(vol, (vector<int>{1, 0}));

    const auto& vol_p = view.getVoluntaryActionHistoryPlayerIdx()[PREFLOP];
    ASSERT_EQ(vol_p.size(), vol.size());
    EXPECT_EQ(vol_p, (vector<int>{1, 0}));
}
