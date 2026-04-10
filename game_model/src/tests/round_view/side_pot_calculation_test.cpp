#include "hand_data/bet_type.h"
#include "round_view/round.h"
#include <gtest/gtest.h>

#include "test_utils.h"

// ============================================================================
// Side Pot Calculation Tests
// ============================================================================
class SidePotCalculationTest : public ::testing::Test {};

// Three-way preflop all-in with a raise creates a main pot and a side pot.
TEST_F(SidePotCalculationTest, SidePotCreatedByShortAllInAndRaise) {
    Round round({10, 10, 3}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();
    view.postBigBlind();

    BetResult allin_raise = view.collectBet(3);
    EXPECT_EQ(allin_raise.bet_type, ALLIN_RAISE);

    BetResult raise = view.collectBet(5);
    EXPECT_EQ(raise.bet_type, RAISE);

    BetResult call = view.collectBet(4);
    EXPECT_EQ(call.bet_type, CALL);

    vector<Pot<>> pots = view.getPotsChips();
    ASSERT_EQ(pots.size(), 2u);
    EXPECT_EQ(pots[0].amount, 9);
    EXPECT_EQ(pots[0].players, vector<int>({0, 1, 2}));
    EXPECT_EQ(pots[1].amount, 6);
    EXPECT_EQ(pots[1].players, vector<int>({0, 1}));

    dealDeterministicHands(view, 0);
    advanceToShowdownWithDefaultBoard(view);
    view.distributeWinnings();

    vector<Pot<>> winning_pots = view.getWinningsPotsChips();
    ASSERT_EQ(winning_pots.size(), 2u);
    EXPECT_EQ(winning_pots[0].amount, 9);
    EXPECT_EQ(winning_pots[0].players, vector<int>({0}));
    EXPECT_EQ(winning_pots[1].amount, 6);
    EXPECT_EQ(winning_pots[1].players, vector<int>({0}));

    EXPECT_EQ(view.getPlayerStacks(), vector<int>({19, 4, 0}));
}

// A folded player’s dead money still contributes to the pot but cannot win it.
TEST_F(SidePotCalculationTest, FoldedPlayerDeadMoneyInPot) {
    Round round({10, 10, 10}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();
    view.postBigBlind();

    BetResult raise = view.collectBet(6);
    EXPECT_EQ(raise.bet_type, RAISE);

    BetResult fold = view.collectBet(-1);
    EXPECT_EQ(fold.bet_type, FOLD);
    EXPECT_TRUE(view.hasPlayerFolded(0));

    BetResult call = view.collectBet(4);
    EXPECT_EQ(call.bet_type, CALL);

    vector<Pot<>> pots = view.getPotsChips();
    ASSERT_EQ(pots.size(), 1u);
    EXPECT_EQ(pots[0].amount, 13);
    EXPECT_EQ(pots[0].players, vector<int>({1, 2}));

    dealDeterministicHands(view, 1);
    advanceToShowdownWithDefaultBoard(view);
    view.distributeWinnings();

    vector<Pot<>> winning_pots = view.getWinningsPotsChips();
    ASSERT_EQ(winning_pots.size(), 1u);
    EXPECT_EQ(winning_pots[0].amount, 13);
    EXPECT_EQ(winning_pots[0].players, vector<int>({1}));

    EXPECT_EQ(view.getPlayerStacks(), vector<int>({9, 17, 4}));
}

// Six-max hand with multiple folds and a turn side pot, validating betting flow and showdown payouts.
TEST_F(SidePotCalculationTest, SixMaxTurnSidePotWithFoldsAndShowdown) {
    Round round({30, 200, 200, 200, 200, 200}, 1, 2);
    RoundView& view = round.view();

    view.dealPlayerHand(0, {Card::cardStringToIndex("Qh"), Card::cardStringToIndex("Jh")});
    view.dealPlayerHand(1, {Card::cardStringToIndex("9c"), Card::cardStringToIndex("9d")});
    view.dealPlayerHand(2, {Card::cardStringToIndex("Ad"), Card::cardStringToIndex("As")});
    view.dealPlayerHand(3, {Card::cardStringToIndex("5c"), Card::cardStringToIndex("5d")});
    view.dealPlayerHand(4, {Card::cardStringToIndex("Kc"), Card::cardStringToIndex("Qd")});
    view.dealPlayerHand(5, {Card::cardStringToIndex("8c"), Card::cardStringToIndex("8d")});

    EXPECT_EQ(view.getCurrentStage(), PREFLOP);
    EXPECT_EQ(view.getValueToCall(), 2);
    EXPECT_EQ(view.getMinRaiseTo(), 4);
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);

    BetResult sb = view.postSmallBlind();
    EXPECT_EQ(sb.bet_type, SMALL_BLIND);
    EXPECT_EQ(view.getCurrentPlayerIdx(), 1);
    EXPECT_EQ(view.getValueToCall(), 2);
    EXPECT_EQ(view.getMinRaiseTo(), 4);

    BetResult bb = view.postBigBlind();
    EXPECT_EQ(bb.bet_type, BIG_BLIND);
    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);
    EXPECT_EQ(view.getValueToCall(), 2);
    EXPECT_EQ(view.getMinRaiseTo(), 4);

    BetResult open_raise = view.collectBet(6);
    EXPECT_EQ(open_raise.bet_type, RAISE);
    EXPECT_EQ(view.getCurrentPlayerIdx(), 3);
    EXPECT_EQ(view.getValueToCall(), 6);
    EXPECT_EQ(view.getMinRaiseTo(), 10);

    BetResult fold = view.collectBet(-1);
    EXPECT_EQ(fold.bet_type, FOLD);
    EXPECT_EQ(view.getCurrentPlayerIdx(), 4);
    EXPECT_EQ(view.getValueToCall(), 6);

    BetResult call = view.collectBet(6);
    EXPECT_EQ(call.bet_type, CALL);
    EXPECT_EQ(view.getCurrentPlayerIdx(), 5);
    EXPECT_EQ(view.getValueToCall(), 6);

    BetResult fold2 = view.collectBet(-1);
    EXPECT_EQ(fold2.bet_type, FOLD);
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);
    EXPECT_EQ(view.getValueToCall(), 6);

    BetResult sb_call = view.collectBet(5);
    EXPECT_EQ(sb_call.bet_type, CALL);
    EXPECT_EQ(view.getCurrentPlayerIdx(), 1);
    EXPECT_EQ(view.getValueToCall(), 6);

    BetResult bb_call = view.collectBet(4);
    EXPECT_EQ(bb_call.bet_type, CALL);
    EXPECT_EQ(view.getCurrentPlayerIdx(), -1);
    ASSERT_TRUE(view.stageFinished());

    // Flop: Ah7h2c gives SB QhJh a flush draw, CO AdAs top set, BTN KcQd no pair.
    // SB checks, BB folds pocket 9s, CO bets 8, BTN+SB call.
    view.advanceToFlop(
        Card::cardStringToIndex("Ah"),
        Card::cardStringToIndex("7h"),
        Card::cardStringToIndex("2c")
    );
    EXPECT_EQ(view.getCurrentStage(), FLOP);
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);
    EXPECT_EQ(view.getValueToCall(), 0);
    EXPECT_EQ(view.getMinRaiseTo(), 2);  // big blind is 2

    BetResult flop_check = view.collectBet(0);
    EXPECT_EQ(flop_check.bet_type, CHECK);
    EXPECT_EQ(view.getCurrentPlayerIdx(), 1);

    BetResult bb_fold = view.collectBet(-1);
    EXPECT_EQ(bb_fold.bet_type, FOLD);
    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);

    BetResult flop_bet = view.collectBet(8);
    EXPECT_EQ(flop_bet.bet_type, BET);
    EXPECT_EQ(view.getCurrentPlayerIdx(), 4);
    EXPECT_EQ(view.getValueToCall(), 8);
    EXPECT_EQ(view.getMinRaiseTo(), 16);

    BetResult flop_call = view.collectBet(8);
    EXPECT_EQ(flop_call.bet_type, CALL);
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);

    BetResult sb_call_flop = view.collectBet(8);
    EXPECT_EQ(sb_call_flop.bet_type, CALL);
    EXPECT_EQ(view.getCurrentPlayerIdx(), -1);
    ASSERT_TRUE(view.stageFinished());

    // Turn: 9h completes SB flush; CO still top set; BTN picks up pair of 9s.
    // SB shoves short for 16, CO raises to 40, BTN calls.
    view.advanceToTurn(Card::cardStringToIndex("9h"));
    EXPECT_EQ(view.getCurrentStage(), TURN);
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);
    EXPECT_EQ(view.getValueToCall(), 0);
    EXPECT_EQ(view.getMinRaiseTo(), 2);  // big blind is 2

    BetResult sb_allin = view.collectBet(16);
    EXPECT_EQ(sb_allin.bet_type, ALLIN_BET);
    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);
    EXPECT_EQ(view.getValueToCall(), 16);
    EXPECT_EQ(view.getMinRaiseTo(), 32);

    BetResult turn_raise = view.collectBet(40);
    EXPECT_EQ(turn_raise.bet_type, RAISE);
    EXPECT_EQ(view.getCurrentPlayerIdx(), 4);
    EXPECT_EQ(view.getValueToCall(), 40);
    EXPECT_EQ(view.getMinRaiseTo(), 64);

    BetResult turn_call = view.collectBet(40);
    EXPECT_EQ(turn_call.bet_type, CALL);
    EXPECT_EQ(view.getCurrentPlayerIdx(), -1);
    ASSERT_TRUE(view.stageFinished());

    // River: Kd pairs BTN and makes KQ pair; CO checks, BTN checks.
    view.advanceToRiver(Card::cardStringToIndex("Kd"));
    EXPECT_EQ(view.getCurrentStage(), RIVER);
    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);
    EXPECT_EQ(view.getValueToCall(), 0);
    EXPECT_EQ(view.getMinRaiseTo(), 2);  // big blind is 2

    BetResult river_check = view.collectBet(0);
    EXPECT_EQ(river_check.bet_type, CHECK);
    EXPECT_EQ(view.getCurrentPlayerIdx(), 4);

    BetResult river_check2 = view.collectBet(0);
    EXPECT_EQ(river_check2.bet_type, CHECK);
    EXPECT_EQ(view.getCurrentPlayerIdx(), -1);
    ASSERT_TRUE(view.stageFinished());

    // Showdown: SB flush wins main pot; CO set of aces wins side pot vs BTN pair.
    view.advanceToShowdown();
    view.distributeWinnings();

    vector<Pot<>> winning_pots = view.getWinningsPotsChips();
    ASSERT_EQ(winning_pots.size(), 2u);
    EXPECT_EQ(winning_pots[0].amount, 96);
    EXPECT_EQ(winning_pots[0].players, vector<int>({0}));
    EXPECT_EQ(winning_pots[1].amount, 48);
    EXPECT_EQ(winning_pots[1].players, vector<int>({2}));

    EXPECT_EQ(view.getPlayerStacks(), vector<int>({96, 194, 194, 200, 146, 200}));
}

// Multiway pot with one player all-in on flop and two others battling in side pot.
TEST_F(SidePotCalculationTest, MultiwayFlopAllinWithSidePotBattle) {
    Round round({50, 200, 200}, 1, 2);
    RoundView& view = round.view();

    // Short stack has 22, Player 1 has AK, Player 2 has QQ
    view.dealPlayerHand(0, {Card::cardStringToIndex("2h"), Card::cardStringToIndex("2d")});
    view.dealPlayerHand(1, {Card::cardStringToIndex("Ac"), Card::cardStringToIndex("Kc")});
    view.dealPlayerHand(2, {Card::cardStringToIndex("Qh"), Card::cardStringToIndex("Qd")});

    view.postSmallBlind();
    view.postBigBlind();

    // Player 2 raises to 6
    BetResult open = view.collectBet(6);
    EXPECT_EQ(open.bet_type, RAISE);

    // Player 0 (short) calls
    BetResult call0 = view.collectBet(5);
    EXPECT_EQ(call0.bet_type, CALL);

    // Player 1 calls
    BetResult call1 = view.collectBet(4);
    EXPECT_EQ(call1.bet_type, CALL);
    ASSERT_TRUE(view.stageFinished());

    EXPECT_EQ(view.getCurrentPlayerIdx(), -1);
    // Flop: 2s 8c Kd - short stack hits set, AK hits top pair, QQ still overpair
    // pot is 18 - 6 from each
    view.advanceToFlop(
        Card::cardStringToIndex("2s"),
        Card::cardStringToIndex("8c"),
        Card::cardStringToIndex("Kd")
    );

    // Short stack (player 0) goes all-in for 44
    BetResult short_allin = view.collectBet(44);
    EXPECT_EQ(short_allin.bet_type, ALLIN_BET);

    // Player 1 raises to 100
    BetResult raise1 = view.collectBet(100);
    EXPECT_EQ(raise1.bet_type, RAISE);

    // Player 2 calls 100
    BetResult call2 = view.collectBet(100);
    EXPECT_EQ(call2.bet_type, CALL);
    ASSERT_TRUE(view.stageFinished());

    // Check pot structure
    vector<Pot<>> pots = view.getPotsChips();
    ASSERT_EQ(pots.size(), 2u);
    EXPECT_EQ(pots[0].amount, 150);  // Main: 50*3
    EXPECT_EQ(pots[1].amount, 112);  // Side: 56*2 (100-44=56 each)

    EXPECT_EQ(view.getCurrentPlayerIdx(), -1);
    // Turn: Ah - AK improves to two pair
    view.advanceToTurn(Card::cardStringToIndex("Ah"));

    // Player 1 checks
    view.collectBet(0);

    // Player 2 checks
    view.collectBet(0);

    EXPECT_EQ(view.getCurrentPlayerIdx(), -1);
    // River: 9s - no change
    view.advanceToRiver(Card::cardStringToIndex("9s"));

    // Player 1 bets 50
    BetResult river_bet = view.collectBet(50);
    EXPECT_EQ(river_bet.bet_type, BET);

    // Player 2 folds
    BetResult fold2 = view.collectBet(-1);
    EXPECT_EQ(fold2.bet_type, FOLD);

    EXPECT_EQ(view.getCurrentPlayerIdx(), -1);
    ASSERT_TRUE(view.stageFinished());

    view.advanceToShowdown();
    EXPECT_TRUE(view.roundFinished());

    view.distributeWinnings();

    // Set of 2s wins main pot, AK wins side pot (since QQ folded)
    vector<Pot<>> winning_pots = view.getWinningsPotsChips();
    ASSERT_EQ(winning_pots.size(), 3);
    EXPECT_EQ(winning_pots[0].amount, 150);
    EXPECT_EQ(winning_pots[0].players, vector<int>({0}));  // 22 wins main

    EXPECT_EQ(winning_pots[1].amount, 112);
    EXPECT_EQ(winning_pots[1].players, vector<int>({1}));

    // uncalled portion of the blind returned to BB
    EXPECT_EQ(winning_pots[2].amount, 50);
    EXPECT_EQ(winning_pots[2].players, vector<int>({1}));

    EXPECT_EQ(view.getPlayerStacks(), vector<int>({150, 206, 94}));
}

TEST_F(SidePotCalculationTest, NinePlayerMultipleSidePots) {
    // Stacks: 10, 20, 30, 40, 50, 60, 70, 80, 90
    Round round({10, 20, 30, 40, 50, 60, 70, 80, 90}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();
    view.postBigBlind();

    // All players go all-in preflop
    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);
    EXPECT_EQ(view.collectBet(30).bet_type, ALLIN_RAISE);   // Player 2 all-in
    EXPECT_EQ(view.collectBet(40).bet_type, ALLIN_RAISE);   // Player 3 all-in
    EXPECT_EQ(view.collectBet(50).bet_type, ALLIN_RAISE);   // Player 4 all-in
    EXPECT_EQ(view.collectBet(60).bet_type, ALLIN_RAISE);   // Player 5 all-in
    EXPECT_EQ(view.collectBet(70).bet_type, ALLIN_RAISE);   // Player 6 all-in
    EXPECT_EQ(view.collectBet(80).bet_type, ALLIN_RAISE);   // Player 7 all-in
    EXPECT_EQ(view.collectBet(90).bet_type, ALLIN_RAISE);   // Player 8 all-in
    EXPECT_EQ(view.collectBet(9).bet_type, ALLIN_CALL);    // Player 0 all-in (SB, 1 already posted)
    EXPECT_EQ(view.collectBet(18).bet_type, ALLIN_CALL);   // Player 1 all-in (BB, 2 already posted)

    ASSERT_TRUE(view.stageFinished());

    // Should create 8 side pots + 1 "return uncalled" pot
    vector<Pot<>> pots = view.getPotsChips();
    EXPECT_EQ(pots.size(), 9);

    // Main pot: 10 * 9 = 90
    EXPECT_EQ(pots[0].amount, 90);
    EXPECT_EQ(pots[0].players.size(), 9u);

    // Side pot 1: (20-10) * 8 = 80
    EXPECT_EQ(pots[1].amount, 80);
    EXPECT_EQ(pots[1].players.size(), 8u);

    // Side pot 2: (30-20) * 7 = 70
    EXPECT_EQ(pots[2].amount, 70);
    EXPECT_EQ(pots[2].players.size(), 7u);

    // Continue pattern...
    EXPECT_EQ(pots[3].amount, 60);  // (40-30) * 6
    EXPECT_EQ(pots[4].amount, 50);  // (50-40) * 5
    EXPECT_EQ(pots[5].amount, 40);  // (60-50) * 4
    EXPECT_EQ(pots[6].amount, 30);  // (70-60) * 3
    EXPECT_EQ(pots[7].amount, 20);  // (80-70) * 2
    EXPECT_EQ(pots[8].amount, 10);  // (90-80) * 1

    // Total should be 90+80+70+60+50+40+30+20+10 = 450 (sum of all stacks)
    int total_in_pots = 0;
    for (const auto& pot : pots) {
        total_in_pots += pot.amount;
    }
    EXPECT_EQ(total_in_pots, 450);

    // Player 8 (90 chips, biggest stack) wins all
    dealDeterministicHands(view, 8);
    advanceToShowdownWithDefaultBoard(view);
    view.distributeWinnings();

    EXPECT_EQ(view.getPlayerStackChips(0), 0);
    EXPECT_EQ(view.getPlayerStackChips(1), 0);
    EXPECT_EQ(view.getPlayerStackChips(2), 0);
    EXPECT_EQ(view.getPlayerStackChips(3), 0);
    EXPECT_EQ(view.getPlayerStackChips(4), 0);
    EXPECT_EQ(view.getPlayerStackChips(5), 0);
    EXPECT_EQ(view.getPlayerStackChips(6), 0);
    EXPECT_EQ(view.getPlayerStackChips(7), 0);
    EXPECT_EQ(view.getPlayerStackChips(8), 450);
    
    EXPECT_EQ(sumStacks(view.getPlayerStacks()), 450);
}


TEST_F(SidePotCalculationTest, NinePlayerMultipleSidePots2) {
    // Stacks: 10, 20, 30, 40, 50, 60, 70, 80, 90
    Round round({10, 20, 30, 40, 50, 60, 70, 80, 90}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();
    view.postBigBlind();

    // All players go all-in preflop
    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);
    EXPECT_EQ(view.collectBet(30).bet_type, ALLIN_RAISE);   // Player 2 all-in
    EXPECT_EQ(view.collectBet(40).bet_type, ALLIN_RAISE);   // Player 3 all-in
    EXPECT_EQ(view.collectBet(50).bet_type, ALLIN_RAISE);   // Player 4 all-in
    EXPECT_EQ(view.collectBet(60).bet_type, ALLIN_RAISE);   // Player 5 all-in
    EXPECT_EQ(view.collectBet(70).bet_type, ALLIN_RAISE);   // Player 6 all-in
    EXPECT_EQ(view.collectBet(80).bet_type, ALLIN_RAISE);   // Player 7 all-in
    EXPECT_EQ(view.collectBet(90).bet_type, ALLIN_RAISE);   // Player 8 all-in
    EXPECT_EQ(view.collectBet(9).bet_type, ALLIN_CALL);    // Player 0 all-in (SB, 1 already posted)
    EXPECT_EQ(view.collectBet(18).bet_type, ALLIN_CALL);   // Player 1 all-in (BB, 2 already posted)

    ASSERT_TRUE(view.stageFinished());

    // Should create 8 side pots + 1 "return uncalled" pot
    vector<Pot<>> pots = view.getPotsChips();
    EXPECT_EQ(pots.size(), 9);

    // Main pot: 10 * 9 = 90
    EXPECT_EQ(pots[0].amount, 90);
    EXPECT_EQ(pots[0].players.size(), 9u);

    // Side pot 1: (20-10) * 8 = 80
    EXPECT_EQ(pots[1].amount, 80);
    EXPECT_EQ(pots[1].players.size(), 8u);

    // Side pot 2: (30-20) * 7 = 70
    EXPECT_EQ(pots[2].amount, 70);
    EXPECT_EQ(pots[2].players.size(), 7u);

    // Continue pattern...
    EXPECT_EQ(pots[3].amount, 60);  // (40-30) * 6
    EXPECT_EQ(pots[4].amount, 50);  // (50-40) * 5
    EXPECT_EQ(pots[5].amount, 40);  // (60-50) * 4
    EXPECT_EQ(pots[6].amount, 30);  // (70-60) * 3
    EXPECT_EQ(pots[7].amount, 20);  // (80-70) * 2
    EXPECT_EQ(pots[8].amount, 10);  // (90-80) * 1

    // Total should be 90+80+70+60+50+40+30+20+10 = 450 (sum of all stacks)
    int total_in_pots = 0;
    for (const auto& pot : pots) {
        total_in_pots += pot.amount;
    }
    EXPECT_EQ(total_in_pots, 450);

    
    view.dealPlayerHands({
        {Card::cardStringToIndex("As"), Card::cardStringToIndex("Ad")},
        {Card::cardStringToIndex("Ks"), Card::cardStringToIndex("Kd")},
        {Card::cardStringToIndex("Qs"), Card::cardStringToIndex("Qd")},
        {Card::cardStringToIndex("Js"), Card::cardStringToIndex("Jd")},
        {Card::cardStringToIndex("Ts"), Card::cardStringToIndex("Td")},
        {Card::cardStringToIndex("9s"), Card::cardStringToIndex("9d")},
        {Card::cardStringToIndex("8s"), Card::cardStringToIndex("8d")},
        {Card::cardStringToIndex("Ac"), Card::cardStringToIndex("3c")},
        {Card::cardStringToIndex("Ah"), Card::cardStringToIndex("2d")}
    });

    view.advanceToFlop(
        Card::cardStringToIndex("2s"),
        Card::cardStringToIndex("3d"),
        Card::cardStringToIndex("4h")
    );
    view.advanceToTurn(Card::cardStringToIndex("5s"));
    view.advanceToRiver(Card::cardStringToIndex("7c"));

    view.advanceToShowdown();

    view.distributeWinnings();

    // players 0, 7 and 8 have a wheel straight
    // players 0, 7 and 8 put 10, 80 and 90 chips in the pot

    // main stack is of size 90: 0,7,8 get 30 each
    // for the player 8, out of 90, 10 are returned, 10 go to main pot, 70 go to side pot
    // player 7 and 8 contest pot of size 0 + 10 + 20 + 30 + 40 + 50 + 60 + 70 + 70 = 350
    // player 7 gets 175 from it
    // player 8 gets 175 from it + has 10 returned
    
    EXPECT_EQ(view.getPlayerStackChips(0), 30);
    EXPECT_EQ(view.getPlayerStackChips(1), 0);
    EXPECT_EQ(view.getPlayerStackChips(2), 0);
    EXPECT_EQ(view.getPlayerStackChips(3), 0);
    EXPECT_EQ(view.getPlayerStackChips(4), 0);
    EXPECT_EQ(view.getPlayerStackChips(5), 0);
    EXPECT_EQ(view.getPlayerStackChips(6), 0);
    EXPECT_EQ(view.getPlayerStackChips(7), 30 + 175);
    EXPECT_EQ(view.getPlayerStackChips(8), 30 + 175 + 10);
    
    EXPECT_EQ(sumStacks(view.getPlayerStacks()), 450);
}



TEST_F(SidePotCalculationTest, SixPlayerVariedActionMultiStreet) {
    Round round({100, 150, 200, 250, 300, 350}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();
    view.postBigBlind();

    // Preflop: various actions
    view.collectBet(6);    // Player 2 raises
    view.collectBet(6);    // Player 3 calls
    view.collectBet(-1);   // Player 4 folds
    view.collectBet(6);    // Player 5 calls
    view.collectBet(5);    // Player 0 (SB) calls
    view.collectBet(4);    // Player 1 (BB) calls

    ASSERT_TRUE(view.stageFinished());

    // Flop: Player 0 all-in, others act
    view.advanceToFlop(
        Card::cardStringToIndex("Ah"),
        Card::cardStringToIndex("Kd"),
        Card::cardStringToIndex("Qc")
    );

    view.collectBet(94);   // Player 0 all-in for remaining 94
    view.collectBet(-1);   // Player 1 folds
    view.collectBet(94);   // Player 2 calls
    view.collectBet(94);   // Player 3 calls
    view.collectBet(94);   // Player 5 calls

    ASSERT_TRUE(view.stageFinished());

    // Verify pot structure
    vector<Pot<>> pots = view.getPotsChips();
    EXPECT_GE(pots.size(), 1u);

    // Main pot: 100 (player 0 all-in) * 4 remaining players + dead money from BB fold
    int expected_main = 100 * 4 + 6;  // 406
    EXPECT_EQ(pots[0].amount, expected_main);
}
