#include "hand_data/bet_type.h"
#include "round_view/cards_view.h"
#include "round_view/round.h"
#include <gtest/gtest.h>

#include "test_utils.h"

// ============================================================================
// Showdown Tests
// ============================================================================
class ShowdownTest : public ::testing::Test {};

// Showdown with three different all-in stack sizes splits main and side pots by hand strength.
TEST_F(ShowdownTest, ShowdownSidePotsSplitByHandStrength) {
    Round round({10, 6, 4}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();
    view.postBigBlind();

    BetResult allin_raise = view.collectBet(4);
    EXPECT_EQ(allin_raise.bet_type, ALLIN_RAISE);

    BetResult raise = view.collectBet(7);
    EXPECT_EQ(raise.bet_type, RAISE);

    BetResult allin_call = view.collectBet(4);
    EXPECT_EQ(allin_call.bet_type, ALLIN_CALL);

    view.dealPlayerHand(0, {Card::cardStringToIndex("Kd"), Card::cardStringToIndex("Qs")});
    view.dealPlayerHand(1, {Card::cardStringToIndex("Ah"), Card::cardStringToIndex("Ad")});
    view.dealPlayerHand(2, {Card::cardStringToIndex("6h"), Card::cardStringToIndex("7h")});

    view.advanceToFlop(
        Card::cardStringToIndex("2h"),
        Card::cardStringToIndex("3h"),
        Card::cardStringToIndex("4h")
    );
    view.advanceToTurn(Card::cardStringToIndex("5h"));
    view.advanceToRiver(Card::cardStringToIndex("9c"));
    view.advanceToShowdown();

    view.distributeWinnings();

    vector<Pot<>> winning_pots = view.getWinningsPotsChips();
    ASSERT_EQ(winning_pots.size(), 3u);
    EXPECT_EQ(winning_pots[0].amount, 12);
    EXPECT_EQ(winning_pots[0].players, vector<int>({2}));
    EXPECT_EQ(winning_pots[1].amount, 4);
    EXPECT_EQ(winning_pots[1].players, vector<int>({1}));
    EXPECT_EQ(winning_pots[2].amount, 2);
    EXPECT_EQ(winning_pots[2].players, vector<int>({0}));

    EXPECT_EQ(view.getPlayerStacks(), vector<int>({4, 4, 12}));
}

// Split pot at showdown: two players have identical hands and chop the pot.
TEST_F(ShowdownTest, SplitPotShowdownChop) {
    Round round({100, 100}, 1, 2);
    RoundView& view = round.view();

    // Both players have the same hand value (will play the board)
    view.dealPlayerHand(0, {Card::cardStringToIndex("3h"), Card::cardStringToIndex("4h")});
    view.dealPlayerHand(1, {Card::cardStringToIndex("3d"), Card::cardStringToIndex("4d")});

    view.postSmallBlind();
    view.postBigBlind();

    // SB raises to 6
    BetResult sb_raise = view.collectBet(5);
    EXPECT_EQ(sb_raise.bet_type, RAISE);

    // BB calls
    BetResult bb_call = view.collectBet(4);
    EXPECT_EQ(bb_call.bet_type, CALL);
    ASSERT_TRUE(view.stageFinished());

    // Board: AAKKQ - both players play the board for two pair
    view.advanceToFlop(
        Card::cardStringToIndex("Ah"),
        Card::cardStringToIndex("As"),
        Card::cardStringToIndex("Kc")
    );

    // Both check flop
    view.collectBet(0);
    view.collectBet(0);

    view.advanceToTurn(Card::cardStringToIndex("Kd"));

    // BB bets 10
    BetResult bb_bet = view.collectBet(10);
    EXPECT_EQ(bb_bet.bet_type, BET);

    // SB calls
    BetResult sb_call = view.collectBet(10);
    EXPECT_EQ(sb_call.bet_type, CALL);

    view.advanceToRiver(Card::cardStringToIndex("Qc"));

    // Both check river
    view.collectBet(0);
    view.collectBet(0);

    view.advanceToShowdown();
    view.distributeWinnings();

    // Both players split the pot
    vector<Pot<>> winning_pots = view.getWinningsPotsChips();
    ASSERT_EQ(winning_pots.size(), 1u);
    EXPECT_EQ(winning_pots[0].amount, 32);  // 6+6+10+10 = 32

    // Both players are winners (pot split)
    EXPECT_EQ(winning_pots[0].players.size(), 2u);
    EXPECT_TRUE(
        (winning_pots[0].players == vector<int>({0, 1})) ||
        (winning_pots[0].players == vector<int>({1, 0}))
    );

    // Each gets half: 16 chips back on 16 invested = break even
    EXPECT_EQ(view.getPlayerStacks(), vector<int>({100, 100}));
}

// Odd-chip split: do not assume the house-rule destination of the remainder chip.
TEST_F(ShowdownTest, OddChipSplitPotBetweenTwoWinners) {
    // Use 1/1 blinds; 3 players so we can force an odd pot.
    Round round({100, 100, 100}, 1, 1);
    RoundView& view = round.view();

    // Players 0 and 1 will tie by playing the board (royal flush on board).
    view.dealPlayerHand(0, {Card::cardStringToIndex("2c"), Card::cardStringToIndex("3d")});
    view.dealPlayerHand(1, {Card::cardStringToIndex("4c"), Card::cardStringToIndex("5d")});
    view.dealPlayerHand(2, {Card::cardStringToIndex("9c"), Card::cardStringToIndex("9d")});

    view.postSmallBlind(); // 1
    view.postBigBlind();   // 1

    // BTN calls 1 => pot 3
    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);
    EXPECT_EQ(view.collectBet(1).bet_type, CALL);

    // SB checks, BB checks
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);
    EXPECT_EQ(view.collectBet(0).bet_type, CHECK);
    EXPECT_EQ(view.collectBet(0).bet_type, CHECK);
    ASSERT_TRUE(view.stageFinished());

    // Flop As Ks Qs. SB bets 2, BB calls 2, BTN folds. Pot: 3 + 4 = 7 (odd).
    view.advanceToFlop(
        Card::cardStringToIndex("As"),
        Card::cardStringToIndex("Ks"),
        Card::cardStringToIndex("Qs")
    );
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);
    EXPECT_EQ(view.collectBet(2).bet_type, BET);
    EXPECT_EQ(view.collectBet(2).bet_type, CALL);
    EXPECT_EQ(view.collectBet(-1).bet_type, FOLD);
    ASSERT_TRUE(view.stageFinished());

    // Turn Js, both check
    view.advanceToTurn(Card::cardStringToIndex("Js"));
    EXPECT_EQ(view.collectBet(0).bet_type, CHECK);
    EXPECT_EQ(view.collectBet(0).bet_type, CHECK);
    ASSERT_TRUE(view.stageFinished());

    // River Ts, both check
    view.advanceToRiver(Card::cardStringToIndex("Ts"));
    EXPECT_EQ(view.collectBet(0).bet_type, CHECK);
    EXPECT_EQ(view.collectBet(0).bet_type, CHECK);
    ASSERT_TRUE(view.stageFinished());

    view.advanceToShowdown();
    view.distributeWinnings();

    auto winning_pots = view.getWinningsPotsChips();
    ASSERT_EQ(winning_pots.size(), 1u);
    EXPECT_EQ(winning_pots[0].amount, 7);
    EXPECT_EQ(winning_pots[0].players.size(), 2u);

    const auto stacks = view.getPlayerStacks();
    EXPECT_EQ(stacks[2], 99); // BTN folded after putting 1

    // Split 7 as 3/4 in some order between 0 and 1 (each invested 3 total).
    EXPECT_TRUE(stacks == vector<int>({101, 100, 99}) || stacks == vector<int>({100, 101, 99}))
        << "Actual stacks: [" << stacks[0] << ", " << stacks[1] << ", " << stacks[2] << "]";
    EXPECT_EQ(sumStacks(stacks), 300);
}

TEST_F(ShowdownTest, TwoWaySplitNotDivisibleByThree) {
    Round round({100, 100, 100}, 1, 2);
    RoundView& view = round.view();

    // All three players will tie with same hand (royal flush on board)
    view.dealPlayerHand(0, {Card::cardStringToIndex("2c"), Card::cardStringToIndex("3c")});
    view.dealPlayerHand(1, {Card::cardStringToIndex("4c"), Card::cardStringToIndex("5c")});
    view.dealPlayerHand(2, {Card::cardStringToIndex("6c"), Card::cardStringToIndex("7c")});

    view.postSmallBlind();
    view.postBigBlind();

    EXPECT_EQ(view.collectBet(2).bet_type, CALL);    // Player 2 calls
    EXPECT_EQ(view.collectBet(1).bet_type, CALL);    // Player 0 completes
    EXPECT_EQ(view.collectBet(0).bet_type, CHECK);    // Player 1 checks
    // Pot now = 6

    // Flop: bet to make pot = 10 (not divisible by 3)
    view.advanceToFlop(
        Card::cardStringToIndex("Ah"),
        Card::cardStringToIndex("Kh"),
        Card::cardStringToIndex("Qh")
    );

    EXPECT_EQ(view.collectBet(2).bet_type, BET);    // Player 0 bets 2
    EXPECT_EQ(view.collectBet(2).bet_type, CALL);    // Player 1 calls
    EXPECT_EQ(view.collectBet(2).bet_type, CALL);    // Player 2 calls
    // Pot now = 6 + 6 = 12 (divisible)

    // Turn: bet to make it odd
    view.advanceToTurn(Card::cardStringToIndex("Jh"));

    EXPECT_EQ(view.collectBet(3).bet_type, BET);    // Player 0 bets 1
    EXPECT_EQ(view.collectBet(3).bet_type, CALL);    // Player 1 calls
    EXPECT_EQ(view.collectBet(3).bet_type, CALL);    // Player 2 calls
    // Pot now = 12 + 9 = 21
    // Each player invested 2 + 2 + 1 = 5 chips

    view.advanceToRiver(Card::cardStringToIndex("Th"));

    EXPECT_EQ(view.collectBet(-1).bet_type, FOLD);    // Player 0 folds
    EXPECT_EQ(view.collectBet(0).bet_type, CHECK);   // Player 1 checks
    EXPECT_EQ(view.collectBet(0).bet_type, CHECK);    // Player 2 checks

    view.advanceToShowdown();
    view.distributeWinnings();

    // Two players split 21 chips = 11 + 10
    vector<Pot<>> winning_pots = view.getWinningsPotsChips();
    ASSERT_EQ(winning_pots.size(), 1);
    EXPECT_EQ(winning_pots[0].amount, 21);
    EXPECT_EQ(winning_pots[0].players, vector<int>({1, 2}));

    vector<int> stacks = view.getPlayerStacks();
    // each player invested 7 chips
    EXPECT_EQ(stacks, vector<int>({100 - 7, 100 + 11 - 7, 100 + 10 - 7}));
    EXPECT_EQ(sumStacks(stacks), 300);
}

TEST_F(ShowdownTest, FourWaySplitOddAmount) {
    Round round({100, 100, 100, 100}, 1, 2);
    RoundView& view = round.view();

    // All four will tie (play the board)
    view.dealPlayerHand(0, {Card::cardStringToIndex("2c"), Card::cardStringToIndex("3c")});
    view.dealPlayerHand(1, {Card::cardStringToIndex("4c"), Card::cardStringToIndex("5c")});
    view.dealPlayerHand(2, {Card::cardStringToIndex("6c"), Card::cardStringToIndex("7c")});
    view.dealPlayerHand(3, {Card::cardStringToIndex("8c"), Card::cardStringToIndex("9c")});

    view.postSmallBlind();
    view.postBigBlind();

    // Create pot of 102 chips (not divisible by 4)
    EXPECT_EQ(view.collectBet(25).bet_type, RAISE);   // Player 2 raises to 25
    EXPECT_EQ(view.collectBet(25).bet_type, CALL);   // Player 3 calls
    EXPECT_EQ(view.collectBet(24).bet_type, CALL);   // Player 0 calls (1 already in)
    EXPECT_EQ(view.collectBet(23).bet_type, CALL);   // Player 1 calls (2 already in)
    ASSERT_TRUE(view.stageFinished());

    // Pot = 100, need 2 more for 102
    view.advanceToFlop(
        Card::cardStringToIndex("Ah"),
        Card::cardStringToIndex("Kh"),
        Card::cardStringToIndex("Qh")
    );

    EXPECT_EQ(view.collectBet(0).bet_type, CHECK);
    EXPECT_EQ(view.collectBet(3).bet_type, BET);    // Player 1 bets 1
    EXPECT_EQ(view.collectBet(-1).bet_type, FOLD);   // Player 2 folds
    EXPECT_EQ(view.collectBet(3).bet_type, CALL);    // Player 3 calls
    EXPECT_EQ(view.collectBet(3).bet_type, CALL);    // Player 0 calls
    ASSERT_TRUE(view.stageFinished());
    // Pot = 109

    view.advanceToTurn(Card::cardStringToIndex("Jh"));
    EXPECT_EQ(view.collectBet(0).bet_type, CHECK);
    EXPECT_EQ(view.collectBet(0).bet_type, CHECK);
    EXPECT_EQ(view.collectBet(0).bet_type, CHECK);
    ASSERT_TRUE(view.stageFinished());

    view.advanceToRiver(Card::cardStringToIndex("Th"));
    EXPECT_EQ(view.collectBet(0).bet_type, CHECK);
    EXPECT_EQ(view.collectBet(0).bet_type, CHECK);
    EXPECT_EQ(view.collectBet(0).bet_type, CHECK);
    ASSERT_TRUE(view.stageFinished());

    view.advanceToShowdown();
    view.distributeWinnings();

    // Three players split 103 chips
    // 103 / 3 = 34.33... so splits as 35, 34, 34 or similar
    vector<Pot<>> winning_pots = view.getWinningsPotsChips();
    ASSERT_EQ(winning_pots.size(), 1u);
    EXPECT_EQ(winning_pots[0].amount, 109);
    EXPECT_EQ(winning_pots[0].players.size(), 3u);

    auto stacks = view.getPlayerStacks();
    EXPECT_EQ(sumStacks(stacks), 400);  // Chip conservation

    // Player 2 folded, should have 75 (started 100, lost 25)
    EXPECT_EQ(stacks[2], 75);
}

TEST_F(ShowdownTest, ThreeWayTieForMainPotClearWinnerSide) {
    Round round({50, 100, 100, 100}, 1, 2);
    RoundView& view = round.view();

    // Player 0 will have best hand, players 1,2,3 will tie on main pot
    view.dealPlayerHand(0, {Card::cardStringToIndex("As"), Card::cardStringToIndex("Ad")});  // Aces
    view.dealPlayerHand(1, {Card::cardStringToIndex("2h"), Card::cardStringToIndex("3h")});  // Weak
    view.dealPlayerHand(2, {Card::cardStringToIndex("2d"), Card::cardStringToIndex("3d")});  // Weak
    view.dealPlayerHand(3, {Card::cardStringToIndex("2c"), Card::cardStringToIndex("3c")});  // Weak

    view.postSmallBlind();
    view.postBigBlind();

    view.collectBet(50);   // Player 2 raises to 50
    view.collectBet(50);   // Player 3 calls
    view.collectBet(49);   // Player 0 all-in (1 already in)
    view.collectBet(48);   // Player 1 calls (2 already in)

    ASSERT_TRUE(view.stageFinished());

    // Main pot: 50 * 4 = 200
    // No side pot since player 0 had shortest stack and everyone called

    // Board makes players 1,2,3 have same hand (but player 0 has aces)
    view.advanceToFlop(
        Card::cardStringToIndex("5h"),
        Card::cardStringToIndex("7c"),
        Card::cardStringToIndex("9s")
    );
    EXPECT_EQ(view.getCurrentPlayerIdx(), 1);
    EXPECT_EQ(view.collectBet(0).bet_type, CHECK);
    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);
    EXPECT_EQ(view.collectBet(0).bet_type, CHECK);
    EXPECT_EQ(view.getCurrentPlayerIdx(), 3);
    EXPECT_EQ(view.collectBet(0).bet_type, CHECK);
    ASSERT_TRUE(view.stageFinished());
    
    view.advanceToTurn(Card::cardStringToIndex("Jd"));
    EXPECT_EQ(view.getCurrentPlayerIdx(), 1);
    EXPECT_EQ(view.collectBet(0).bet_type, CHECK);
    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);
    EXPECT_EQ(view.collectBet(0).bet_type, CHECK);
    EXPECT_EQ(view.getCurrentPlayerIdx(), 3);
    EXPECT_EQ(view.collectBet(0).bet_type, CHECK);
    ASSERT_TRUE(view.stageFinished());
   
    view.advanceToRiver(Card::cardStringToIndex("Ks"));
    EXPECT_EQ(view.getCurrentPlayerIdx(), 1);
    EXPECT_EQ(view.collectBet(0).bet_type, CHECK);
    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);
    EXPECT_EQ(view.collectBet(0).bet_type, CHECK);
    EXPECT_EQ(view.getCurrentPlayerIdx(), 3);
    EXPECT_EQ(view.collectBet(0).bet_type, CHECK);
    ASSERT_TRUE(view.stageFinished());
    
    view.advanceToShowdown();

    view.distributeWinnings();

    // Player 0 (aces) should win the whole pot
    vector<Pot<>> winning_pots = view.getWinningsPotsChips();
    ASSERT_GE(winning_pots.size(), 1u);
    EXPECT_EQ(winning_pots[0].players, vector<int>({0}));

    EXPECT_EQ(view.getPlayerStackChips(0), 200);
}
