#include "round_view/round.h"
#include <gtest/gtest.h>

#include "test_utils.h"

// ============================================================================
// Preflop Action Tests
// ============================================================================
class PreflopActionTest : public ::testing::Test {};

// Heads-up blinds with an immediate preflop fold ends the round and awards the pot.
TEST_F(PreflopActionTest, BasicTest) {
    Round round({10, 10}, 1, 2);
    RoundView& view = round.view();

    EXPECT_EQ(view.getNumberOfPlayers(), 2);
    // Heads-up: post blinds, then SB (button) folds preflop, BB wins blinds.
    EXPECT_EQ(view.getCurrentStage(), PREFLOP);
    EXPECT_EQ(view.needSmallBlind(), true);
    EXPECT_EQ(view.needBigBlind(), true);
    EXPECT_EQ(view.getValueToCall(), 2);
    EXPECT_EQ(view.getCurrentPlayerIdx(), 1);

    BetResult sb = view.postSmallBlind();
    EXPECT_EQ(sb.bet_type, SMALL_BLIND);
    EXPECT_EQ(view.getPlayerStackChips(1), 9);

    BetResult bb = view.postBigBlind();
    EXPECT_EQ(bb.bet_type, BIG_BLIND);
    EXPECT_EQ(view.getPlayerStackChips(0), 8);

    int current_player = view.getCurrentPlayerIdx();
    BetResult fold = view.collectBet(-1);
    EXPECT_EQ(fold.bet_type, FOLD);
    EXPECT_EQ(view.hasPlayerFolded(current_player), true);
    EXPECT_EQ(view.roundFinished(), true);

    view.distributeWinnings();
    vector<Pot<>> winning_pots = view.getWinningsPotsChips();
    ASSERT_EQ(winning_pots.size(), 2);
    EXPECT_EQ(winning_pots[0].amount, 2);
    EXPECT_EQ(winning_pots[0].players, vector<int>({0}));
    EXPECT_EQ(winning_pots[1].amount, 1);  // un-called portion of the blind returned to BB
    EXPECT_EQ(winning_pots[1].players, vector<int>({0}));

    EXPECT_EQ(view.getPlayerStackChips(0), 11);
    EXPECT_EQ(view.getPlayerStackChips(1), 9);
}

// Heads-up: SB completes, BB must still act (check/raise) before the flop is dealt.
TEST_F(PreflopActionTest, HeadsUpBbHasOptionAfterSbCompletes) {
    Round round({100, 100}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();  // player 1 posts 1
    view.postBigBlind();    // player 0 posts 2

    // SB completes to 2
    EXPECT_EQ(view.getCurrentPlayerIdx(), 1);
    BetResult sb_complete = view.collectBet(1);
    EXPECT_EQ(sb_complete.bet_type, CALL);

    // BB option (to_call should be 0)
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);
    EXPECT_EQ(view.getCurrentPlayerValueToCall(), 0);
    BetResult bb_check = view.collectBet(0);
    EXPECT_EQ(bb_check.bet_type, CHECK);
    ASSERT_TRUE(view.stageFinished());
}

// Squeeze play preflop: open raise, one caller, big 3-bet from blinds forces folds.
TEST_F(PreflopActionTest, SqueezePlayWinsPreflop) {
    Round round({200, 200, 200, 200}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();  // Player 0 posts 1
    view.postBigBlind();    // Player 1 posts 2

    // UTG (player 2) opens to 6
    BetResult utg_open = view.collectBet(6);
    EXPECT_EQ(utg_open.bet_type, RAISE);
    EXPECT_EQ(view.getMinRaiseTo(), 10);

    // BTN (player 3) flat calls
    BetResult btn_call = view.collectBet(6);
    EXPECT_EQ(btn_call.bet_type, CALL);

    // SB (player 0) squeezes to 30 (uncalled portion should be refunded when everyone folds)
    BetResult sb_squeeze = view.collectBet(29);  // 1 already posted, so 29 more
    EXPECT_EQ(sb_squeeze.bet_type, RAISE);
    EXPECT_EQ(view.getValueToCall(), 30);

    // BB folds
    BetResult bb_fold = view.collectBet(-1);
    EXPECT_EQ(bb_fold.bet_type, FOLD);

    // UTG folds
    BetResult utg_fold = view.collectBet(-1);
    EXPECT_EQ(utg_fold.bet_type, FOLD);

    // BTN folds
    BetResult btn_fold = view.collectBet(-1);
    EXPECT_EQ(btn_fold.bet_type, FOLD);

    EXPECT_TRUE(view.roundFinished());

    view.distributeWinnings();

    // SB wins dead money (2 from BB + 6 from UTG + 6 from BTN = 14)
    vector<Pot<>> winning_pots = view.getWinningsPotsChips();
    ASSERT_EQ(winning_pots.size(), 2);
    EXPECT_EQ(winning_pots[0].amount, 20);  // 1+2+6+6+6-1 = 20
    // (SB30+BB2+UTG6+BTN6) - (30-6 refund) = 20
    EXPECT_EQ(winning_pots[0].players, vector<int>({0}));
    EXPECT_EQ(winning_pots[1].amount, 24);  // un-called portion of the squeeze returned to SB
    EXPECT_EQ(winning_pots[1].players, vector<int>({0}));

    EXPECT_EQ(view.getPlayerStacks(), vector<int>({214, 198, 194, 194}));
}

// Walk in the big blind: everyone folds preflop, BB wins uncontested.
TEST_F(PreflopActionTest, WalkInBigBlind) {
    Round round({100, 100, 100, 100}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();  // Player 0 posts 1
    view.postBigBlind();    // Player 1 posts 2

    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);

    // UTG folds
    BetResult utg_fold = view.collectBet(-1);
    EXPECT_EQ(utg_fold.bet_type, FOLD);

    // BTN folds
    BetResult btn_fold = view.collectBet(-1);
    EXPECT_EQ(btn_fold.bet_type, FOLD);

    // SB folds
    BetResult sb_fold = view.collectBet(-1);
    EXPECT_EQ(sb_fold.bet_type, FOLD);

    // Round ends - BB wins without seeing a flop
    EXPECT_TRUE(view.roundFinished());

    view.distributeWinnings();

    vector<Pot<>> winning_pots = view.getWinningsPotsChips();
    ASSERT_EQ(winning_pots.size(), 2);
    EXPECT_EQ(winning_pots[0].amount, 2);  // SB (1) + BB (2) - uncalled 1 from BB
    EXPECT_EQ(winning_pots[0].players, vector<int>({1}));
    EXPECT_EQ(winning_pots[1].amount, 1);  // un-called portion of the blind returned to BB
    EXPECT_EQ(winning_pots[1].players, vector<int>({1}));

    // BB wins 1 chip profit (SB)
    EXPECT_EQ(view.getPlayerStacks(), vector<int>({99, 101, 100, 100}));
}

// Preflop 4-bet pot that goes to showdown.
TEST_F(PreflopActionTest, FourBetPotCheckedDownShowdown) {
    Round round({500, 500}, 1, 2);
    RoundView& view = round.view();

    // SB has AKo, BB has JJ
    view.dealPlayerHand(0, {Card::cardStringToIndex("Jh"), Card::cardStringToIndex("Jc")});
    view.dealPlayerHand(1, {Card::cardStringToIndex("Ad"), Card::cardStringToIndex("Ks")});

    view.postSmallBlind();
    view.postBigBlind();

    // SB raises to 6
    BetResult open = view.collectBet(5);
    EXPECT_EQ(open.bet_type, RAISE);
    EXPECT_EQ(view.getMinRaiseTo(), 10);

    // BB 3-bets to 20
    BetResult three_bet = view.collectBet(18);
    EXPECT_EQ(three_bet.bet_type, RAISE);
    EXPECT_EQ(view.getValueToCall(), 20);
    EXPECT_EQ(view.getMinRaiseTo(), 34);  // 20 + 14 (raise of 14)

    // SB 4-bets to 50
    BetResult four_bet = view.collectBet(44);
    EXPECT_EQ(four_bet.bet_type, RAISE);
    EXPECT_EQ(view.getValueToCall(), 50);

    // BB calls
    BetResult call = view.collectBet(30);
    EXPECT_EQ(call.bet_type, CALL);
    ASSERT_TRUE(view.stageFinished());

    // Flop: 7s 4d 2c - dry, missed both
    view.advanceToFlop(
        Card::cardStringToIndex("7s"),
        Card::cardStringToIndex("4d"),
        Card::cardStringToIndex("2c")
    );

    // Both check
    view.collectBet(0);
    view.collectBet(0);

    // Turn: 9h
    view.advanceToTurn(Card::cardStringToIndex("9h"));

    // Both check
    view.collectBet(0);
    view.collectBet(0);

    // River: 3s
    view.advanceToRiver(Card::cardStringToIndex("3s"));

    // Both check
    view.collectBet(0);
    view.collectBet(0);

    view.advanceToShowdown();
    view.distributeWinnings();

    // JJ wins with overpair
    vector<Pot<>> winning_pots = view.getWinningsPotsChips();
    ASSERT_EQ(winning_pots.size(), 1u);
    EXPECT_EQ(winning_pots[0].amount, 100);  // 50+50
    EXPECT_EQ(winning_pots[0].players, vector<int>({0}));

    EXPECT_EQ(view.getPlayerStacks(), vector<int>({550, 450}));
}

TEST_F(PreflopActionTest, ActionOrderCorrectSixWayAfterFolds) {
    Round round({100, 100, 100, 100, 100, 100}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();  // Player 0
    view.postBigBlind();    // Player 1

    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);
    view.collectBet(-1);    // Player 2 folds

    EXPECT_EQ(view.getCurrentPlayerIdx(), 3);
    view.collectBet(6);     // Player 3 raises

    EXPECT_EQ(view.getCurrentPlayerIdx(), 4);
    view.collectBet(-1);    // Player 4 folds

    EXPECT_EQ(view.getCurrentPlayerIdx(), 5);
    view.collectBet(6);     // Player 5 calls

    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);
    view.collectBet(5);     // Player 0 calls

    EXPECT_EQ(view.getCurrentPlayerIdx(), 1);
    view.collectBet(4);     // Player 1 calls

    ASSERT_TRUE(view.stageFinished());

    // Flop: action should go 0, 1, 3, 5 (skipping folded players)
    view.advanceToFlop(
        Card::cardStringToIndex("Ah"),
        Card::cardStringToIndex("Kd"),
        Card::cardStringToIndex("Qc")
    );

    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);
    view.collectBet(0);     // Player 0 checks

    EXPECT_EQ(view.getCurrentPlayerIdx(), 1);
    view.collectBet(0);     // Player 1 checks

    EXPECT_EQ(view.getCurrentPlayerIdx(), 3);
    view.collectBet(10);    // Player 3 bets

    EXPECT_EQ(view.getCurrentPlayerIdx(), 5);
    view.collectBet(-1);    // Player 5 folds

    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);
    view.collectBet(-1);    // Player 0 folds

    EXPECT_EQ(view.getCurrentPlayerIdx(), 1);
    view.collectBet(10);    // Player 1 calls

    ASSERT_TRUE(view.stageFinished());
}
