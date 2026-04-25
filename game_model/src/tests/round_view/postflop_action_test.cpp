#include "round_view/round.h"
#include <gtest/gtest.h>

#include "test_utils.h"

// ============================================================================
// Postflop Action Tests
// ============================================================================
class PostflopActionTest : public ::testing::Test {};

// Limped pot where all players just call preflop, then check it down to showdown.
TEST_F(PostflopActionTest, LimpedPotCheckedDownToShowdown) {
    Round round({100, 100, 100, 100}, 1, 2);
    RoundView& view = round.view();

    // Deal hands: Player 0 has AA, Player 1 has 72o, Player 2 has KQs, Player 3 has JTs
    view.dealPlayerHand(0, {Card::cardStringToIndex("Ah"), Card::cardStringToIndex("As")});
    view.dealPlayerHand(1, {Card::cardStringToIndex("7c"), Card::cardStringToIndex("2d")});
    view.dealPlayerHand(2, {Card::cardStringToIndex("Kh"), Card::cardStringToIndex("Qh")});
    view.dealPlayerHand(3, {Card::cardStringToIndex("Jd"), Card::cardStringToIndex("Td")});

    // Preflop: Post blinds, everyone limps
    view.postSmallBlind();  // Player 0 posts 1
    view.postBigBlind();    // Player 1 posts 2

    BetResult utg_call = view.collectBet(2);  // Player 2 limps
    EXPECT_EQ(utg_call.bet_type, CALL);

    BetResult btn_call = view.collectBet(2);  // Player 3 limps
    EXPECT_EQ(btn_call.bet_type, CALL);

    BetResult sb_complete = view.collectBet(1);  // Player 0 completes SB
    EXPECT_EQ(sb_complete.bet_type, CALL);

    BetResult bb_check = view.collectBet(0);  // Player 1 checks option
    EXPECT_EQ(bb_check.bet_type, CHECK);
    ASSERT_TRUE(view.stageFinished());

    // Flop: 5c 6c 8s - nobody hits, all check
    view.advanceToFlop(
        Card::cardStringToIndex("5c"),
        Card::cardStringToIndex("6c"),
        Card::cardStringToIndex("8s")
    );
    EXPECT_EQ(view.getCurrentStage(), FLOP);

    for (int i = 0; i < 4; i++) {
        BetResult check = view.collectBet(0);
        EXPECT_EQ(check.bet_type, CHECK);
    }
    ASSERT_TRUE(view.stageFinished());

    // Turn: 3h - still nothing, all check
    view.advanceToTurn(Card::cardStringToIndex("3h"));
    EXPECT_EQ(view.getCurrentStage(), TURN);

    for (int i = 0; i < 4; i++) {
        BetResult check = view.collectBet(0);
        EXPECT_EQ(check.bet_type, CHECK);
    }
    ASSERT_TRUE(view.stageFinished());

    // River: 2s - all check
    view.advanceToRiver(Card::cardStringToIndex("2s"));
    EXPECT_EQ(view.getCurrentStage(), RIVER);

    for (int i = 0; i < 4; i++) {
        BetResult check = view.collectBet(0);
        EXPECT_EQ(check.bet_type, CHECK);
    }
    ASSERT_TRUE(view.stageFinished());

    // Showdown: AA wins with just a pair of aces
    view.advanceToShowdown();
    view.distributeWinnings();

    vector<Pot<>> winning_pots = view.getWinningsPotsChips();
    ASSERT_EQ(winning_pots.size(), 1u);
    EXPECT_EQ(winning_pots[0].amount, 8);  // 2 chips from each of 4 players
    EXPECT_EQ(winning_pots[0].players, vector<int>({0}));  // Player 0 wins

    EXPECT_EQ(view.getPlayerStacks(), vector<int>({106, 98, 98, 98}));
}

// Classic check-raise on the flop: player checks, opponent bets, player raises.
TEST_F(PostflopActionTest, FlopCheckRaiseTakesPot) {
    Round round({200, 200}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind(); // Player 1 - small blind / button - posts 1
    view.postBigBlind(); // Player 0 - big blind - posts 2

    // SB (player 1) raises to 6
    EXPECT_EQ(view.getCurrentPlayerIdx(), 1);
    BetResult sb_raise = view.collectBet(5);
    EXPECT_EQ(sb_raise.bet_type, RAISE);

    // BB (player 0) calls
    BetResult bb_call = view.collectBet(4);
    EXPECT_EQ(bb_call.bet_type, CALL);
    ASSERT_TRUE(view.stageFinished());

    // Flop: Ks 7d 2c
    view.advanceToFlop(
        Card::cardStringToIndex("Ks"),
        Card::cardStringToIndex("7d"),
        Card::cardStringToIndex("2c")
    );
    EXPECT_EQ(view.getCurrentStage(), FLOP);
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);  // BB acts first postflop

    // BB checks with the intention to raise
    BetResult bb_check = view.collectBet(0);
    EXPECT_EQ(bb_check.bet_type, CHECK);

    // SB c-bets 8 chips
    BetResult sb_cbet = view.collectBet(8);
    EXPECT_EQ(sb_cbet.bet_type, BET);
    EXPECT_EQ(view.getValueToCall(), 8);
    EXPECT_EQ(view.getMinRaiseTo(), 16);

    // BB check-raises to 24
    BetResult bb_checkraise = view.collectBet(24);
    EXPECT_EQ(bb_checkraise.bet_type, RAISE);
    EXPECT_EQ(view.getValueToCall(), 24);

    // SB folds to the check-raise
    BetResult sb_fold = view.collectBet(-1);
    EXPECT_EQ(sb_fold.bet_type, FOLD);
    EXPECT_TRUE(view.roundFinished());

    view.distributeWinnings();

    // BB wins the pot (12 preflop + 8 c-bet + 8 call portion = 28 chips)
    vector<Pot<>> winning_pots = view.getWinningsPotsChips();
    ASSERT_EQ(winning_pots.size(), 2);
    EXPECT_EQ(winning_pots[0].amount, 28);  // 6+6 preflop + 8+8 flop
    EXPECT_EQ(winning_pots[0].players, vector<int>({0}));
    EXPECT_EQ(winning_pots[1].amount, 16);  // un-called portion of the raise returned to BB
    EXPECT_EQ(winning_pots[1].players, vector<int>({0}));

    EXPECT_EQ(view.getPlayerStacks(), vector<int>({214, 186}));
}

// Double barrel bluff: player bets flop and turn, opponent folds on the turn.
TEST_F(PostflopActionTest, DoubleBarrelBluffSucceeds) {
    Round round({150, 150, 150}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();  // Player 0 posts 1
    view.postBigBlind();    // Player 1 posts 2

    // UTG (player 2) raises to 6
    BetResult utg_raise = view.collectBet(6);
    EXPECT_EQ(utg_raise.bet_type, RAISE);

    // SB (player 0) folds
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);
    BetResult sb_fold = view.collectBet(-1);
    EXPECT_EQ(sb_fold.bet_type, FOLD);

    // BB (player 1) calls
    EXPECT_EQ(view.getCurrentPlayerIdx(), 1);
    BetResult bb_call = view.collectBet(4);
    EXPECT_EQ(bb_call.bet_type, CALL);
    ASSERT_TRUE(view.stageFinished());

    // Flop: Ac Kd 8s - great board to barrel
    view.advanceToFlop(
        Card::cardStringToIndex("Ac"),
        Card::cardStringToIndex("Kd"),
        Card::cardStringToIndex("8s")
    );
    EXPECT_EQ(view.getCurrentStage(), FLOP);

    // BB checks
    BetResult bb_check = view.collectBet(0);
    EXPECT_EQ(bb_check.bet_type, CHECK);

    // UTG (aggressor) c-bets 10
    BetResult utg_cbet = view.collectBet(10);
    EXPECT_EQ(utg_cbet.bet_type, BET);

    // BB calls
    BetResult bb_call_flop = view.collectBet(10);
    EXPECT_EQ(bb_call_flop.bet_type, CALL);
    ASSERT_TRUE(view.stageFinished());

    // Turn: 4c - brick, UTG keeps barreling
    view.advanceToTurn(Card::cardStringToIndex("4c"));
    EXPECT_EQ(view.getCurrentStage(), TURN);

    // BB checks again
    BetResult bb_check_turn = view.collectBet(0);
    EXPECT_EQ(bb_check_turn.bet_type, CHECK);

    // UTG fires second barrel of 25
    BetResult utg_turn_bet = view.collectBet(25);
    EXPECT_EQ(utg_turn_bet.bet_type, BET);

    // BB folds to the pressure
    BetResult bb_fold = view.collectBet(-1);
    EXPECT_EQ(bb_fold.bet_type, FOLD);
    EXPECT_TRUE(view.roundFinished());

    view.distributeWinnings();

    // UTG takes down the pot
    vector<Pot<>> winning_pots = view.getWinningsPotsChips();
    ASSERT_EQ(winning_pots.size(), 2);
    EXPECT_EQ(winning_pots[0].amount, 33);  // 1 + 6 + 6 + 10 + 10 = 33
    EXPECT_EQ(winning_pots[0].players, vector<int>({2}));
    EXPECT_EQ(winning_pots[1].amount, 25);  // un-called portion of the raise returned to UTG
    EXPECT_EQ(winning_pots[1].players, vector<int>({2}));

    EXPECT_EQ(view.getPlayerStacks(), vector<int>({149, 134, 167}));
}

// River value bet gets called and wins at showdown.
TEST_F(PostflopActionTest, RiverValueBetCalledAndWins) {
    Round round({300, 300}, 1, 2);
    RoundView& view = round.view();

    // Player 0 (BB) has AK, Player 1 (SB) has QQ
    view.dealPlayerHand(0, {Card::cardStringToIndex("Ad"), Card::cardStringToIndex("Kd")});
    view.dealPlayerHand(1, {Card::cardStringToIndex("Qh"), Card::cardStringToIndex("Qc")});

    view.postSmallBlind();
    view.postBigBlind();

    // SB limps
    BetResult sb_limp = view.collectBet(1);
    EXPECT_EQ(sb_limp.bet_type, CALL);

    // BB checks
    BetResult bb_check = view.collectBet(0);
    EXPECT_EQ(bb_check.bet_type, CHECK);
    ASSERT_TRUE(view.stageFinished());

    // Flop: As Qd 5c - both hit, but QQ has set
    view.advanceToFlop(
        Card::cardStringToIndex("As"),
        Card::cardStringToIndex("Qd"),
        Card::cardStringToIndex("5c")
    );

    // Both check the flop (trapping)
    view.collectBet(0);  // BB
    view.collectBet(0);  // SB
    ASSERT_TRUE(view.stageFinished());

    // Turn: 7h - brick
    view.advanceToTurn(Card::cardStringToIndex("7h"));

    // Both check turn
    view.collectBet(0);  // BB
    view.collectBet(0);  // SB
    ASSERT_TRUE(view.stageFinished());

    // River: 2s - blank, SB decides to value bet their set
    view.advanceToRiver(Card::cardStringToIndex("2s"));
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);  // BB acts first

    // BB checks
    BetResult bb_river_check = view.collectBet(0);
    EXPECT_EQ(bb_river_check.bet_type, CHECK);

    // SB value bets 15 with set of queens
    BetResult sb_value_bet = view.collectBet(15);
    EXPECT_EQ(sb_value_bet.bet_type, BET);

    // BB calls with top pair top kicker
    BetResult bb_call_river = view.collectBet(15);
    EXPECT_EQ(bb_call_river.bet_type, CALL);
    ASSERT_TRUE(view.stageFinished());

    // Showdown
    view.advanceToShowdown();
    view.distributeWinnings();

    // SB wins with set of queens
    vector<Pot<>> winning_pots = view.getWinningsPotsChips();
    ASSERT_EQ(winning_pots.size(), 1u);
    EXPECT_EQ(winning_pots[0].amount, 34);  // 2+2 + 15+15 = 34
    EXPECT_EQ(winning_pots[0].players, vector<int>({1}));

    EXPECT_EQ(view.getPlayerStacks(), vector<int>({283, 317}));
}

// Multi-street aggression ending in a river fold.
TEST_F(PostflopActionTest, ThreeBarrelBluffFoldsOnRiver) {
    Round round({500, 500}, 2, 4);  // 2/4 blinds for deeper play
    RoundView& view = round.view();

    view.postSmallBlind();  // Player 1 posts 2
    view.postBigBlind();    // Player 0 posts 4

    // SB raises to 12
    BetResult sb_raise = view.collectBet(10);
    EXPECT_EQ(sb_raise.bet_type, RAISE);
    EXPECT_EQ(view.getValueToCall(), 12);

    // BB calls
    BetResult bb_call = view.collectBet(8);
    EXPECT_EQ(bb_call.bet_type, CALL);
    ASSERT_TRUE(view.stageFinished());

    // Flop: 9h 5d 2s - dry board
    view.advanceToFlop(
        Card::cardStringToIndex("9h"),
        Card::cardStringToIndex("5d"),
        Card::cardStringToIndex("2s")
    );

    // BB checks
    view.collectBet(0);

    // SB c-bets 16
    BetResult cbet = view.collectBet(16);
    EXPECT_EQ(cbet.bet_type, BET);

    // BB calls
    BetResult call_flop = view.collectBet(16);
    EXPECT_EQ(call_flop.bet_type, CALL);
    ASSERT_TRUE(view.stageFinished());

    // Turn: Jc
    view.advanceToTurn(Card::cardStringToIndex("Jc"));

    // BB checks
    view.collectBet(0);

    // SB fires 38
    BetResult turn_bet = view.collectBet(38);
    EXPECT_EQ(turn_bet.bet_type, BET);

    // BB calls
    BetResult call_turn = view.collectBet(38);
    EXPECT_EQ(call_turn.bet_type, CALL);
    ASSERT_TRUE(view.stageFinished());

    // River: 3h - brick
    view.advanceToRiver(Card::cardStringToIndex("3h"));

    // BB checks
    view.collectBet(0);

    // SB fires big river bet of 85
    BetResult river_bet = view.collectBet(85);
    EXPECT_EQ(river_bet.bet_type, BET);

    // BB folds
    BetResult bb_fold = view.collectBet(-1);
    EXPECT_EQ(bb_fold.bet_type, FOLD);
    EXPECT_TRUE(view.roundFinished());

    view.distributeWinnings();

    // SB wins
    vector<Pot<>> winning_pots = view.getWinningsPotsChips();
    ASSERT_EQ(winning_pots.size(), 2);
    // Pot: 12+12 + 16+16 + 38+38 = 132 (river bet returned)
    EXPECT_EQ(winning_pots[0].amount, 132);
    EXPECT_EQ(winning_pots[0].players, vector<int>({1}));

    EXPECT_EQ(winning_pots[1].amount, 85);  // un-called portion of the river bet returned to SB
    EXPECT_EQ(winning_pots[1].players, vector<int>({1}));

    // SB invested 12+16+38+85=151, won 217, profit = 66
    // BB invested 12+16+38=66
    EXPECT_EQ(view.getPlayerStacks(), vector<int>({434, 566}));
}

// Folding with a check available should be allowed and should end the round immediately.
TEST_F(PostflopActionTest, FoldWhenCheckAvailableEndsRound) {
    Round round({100, 100}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();
    view.postBigBlind();

    // SB completes
    EXPECT_EQ(view.getCurrentPlayerIdx(), 1);
    EXPECT_EQ(view.collectBet(1).bet_type, CALL);

    // BB checks, preflop ends
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);
    EXPECT_EQ(view.collectBet(0).bet_type, CHECK);
    ASSERT_TRUE(view.stageFinished());

    // Flop: BB can check, but chooses to fold instead.
    view.advanceToFlop(
        Card::cardStringToIndex("Ah"),
        Card::cardStringToIndex("7d"),
        Card::cardStringToIndex("2c")
    );
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);
    EXPECT_EQ(view.getValueToCall(), 0);

    BetResult fold = view.collectBet(-1);
    EXPECT_EQ(fold.bet_type, FOLD);
    EXPECT_TRUE(view.roundFinished());

    view.distributeWinnings();

    // Pot is 4 (2 from each).
    auto winning_pots = view.getWinningsPotsChips();
    ASSERT_EQ(winning_pots.size(), 1u);
    EXPECT_EQ(winning_pots[0].amount, 4);
    EXPECT_EQ(winning_pots[0].players, vector<int>({1}));

    EXPECT_EQ(view.getPlayerStacks(), vector<int>({98, 102}));
}

TEST_F(PostflopActionTest, EveryoneLimpsPreflopThenChecksFlop) {
    Round round({100, 100, 100, 100}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();
    view.postBigBlind();

    // Everyone limps
    view.collectBet(2);    // Player 2 limps
    view.collectBet(2);    // Player 3 limps
    view.collectBet(1);    // Player 0 completes
    view.collectBet(0);    // Player 1 checks

    ASSERT_TRUE(view.stageFinished());
    EXPECT_EQ(view.getCurrentPlayerIdx(), -1);

    // Flop: everyone checks
    view.advanceToFlop(
        Card::cardStringToIndex("Ah"),
        Card::cardStringToIndex("Kd"),
        Card::cardStringToIndex("Qc")
    );

    EXPECT_EQ(view.getCurrentStage(), FLOP);
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);  // SB acts first

    view.collectBet(0);    // Player 0 checks
    view.collectBet(0);    // Player 1 checks
    view.collectBet(0);    // Player 2 checks
    view.collectBet(0);    // Player 3 checks

    ASSERT_TRUE(view.stageFinished());
    EXPECT_EQ(view.getCurrentPlayerIdx(), -1);
}

TEST_F(PostflopActionTest, LastPlayerStandingAfterFlopFolds) {
    Round round({100, 100, 100}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();
    view.postBigBlind();

    // Three-way to flop
    view.collectBet(6);    // Player 2 raises
    view.collectBet(5);    // Player 0 calls
    view.collectBet(4);    // Player 1 calls

    ASSERT_TRUE(view.stageFinished());

    // Flop: two players fold
    view.advanceToFlop(
        Card::cardStringToIndex("Ah"),
        Card::cardStringToIndex("Kd"),
        Card::cardStringToIndex("Qc")
    );

    view.collectBet(0);    // Player 0 checks
    view.collectBet(10);   // Player 1 bets
    view.collectBet(-1);   // Player 2 folds
    view.collectBet(-1);   // Player 0 folds

    // Player 1 should win immediately
    EXPECT_TRUE(view.roundFinished());

    view.distributeWinnings();

    vector<Pot<>> winning_pots = view.getWinningsPotsChips();
    ASSERT_EQ(winning_pots.size(), 2);
    EXPECT_EQ(winning_pots[0].players, vector<int>({1}));
    EXPECT_EQ(winning_pots[0].amount, 18);  // 6*3 = 18
    EXPECT_EQ(winning_pots[1].players, vector<int>({1}));
    EXPECT_EQ(winning_pots[1].amount, 10);  // un-called portion of the bet returned to Player 1

    EXPECT_EQ(view.getPlayerStacks(), vector<int>({94, 112, 94}));
}

// `collectBet(amount)` passes an increment (extra chips this action). Voluntary history must match
// the delta in getPlayerBetChipsCurrentStage for that seat, not the new street total.
TEST_F(PostflopActionTest, VoluntaryHistoryMatchesPerActionChipIncrement) {
    Round round({200, 200}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();
    view.postBigBlind();

    int p = view.getCurrentPlayerIdx();
    int before_street = view.getPlayerBetChipsCurrentStage(p);
    BetResult sb_raise = view.collectBet(5);
    ASSERT_EQ(sb_raise.bet_type, RAISE);
    EXPECT_EQ(view.getPlayerBetChipsCurrentStage(p) - before_street, 5);
    ASSERT_FALSE(view.getVoluntaryActionHistory()[PREFLOP].empty());
    EXPECT_EQ(view.getVoluntaryActionHistory()[PREFLOP].back(), 5);

    p = view.getCurrentPlayerIdx();
    before_street = view.getPlayerBetChipsCurrentStage(p);
    BetResult bb_call = view.collectBet(4);
    ASSERT_EQ(bb_call.bet_type, CALL);
    EXPECT_EQ(view.getPlayerBetChipsCurrentStage(p) - before_street, 4);
    EXPECT_EQ(view.getVoluntaryActionHistory()[PREFLOP].back(), 4);

    ASSERT_EQ(
        view.getVoluntaryActionHistory()[PREFLOP].size(),
        view.getVoluntaryActionHistoryPlayerIdx()[PREFLOP].size()
    );

    view.advanceToFlop(
        Card::cardStringToIndex("Ks"),
        Card::cardStringToIndex("7d"),
        Card::cardStringToIndex("2c")
    );

    p = view.getCurrentPlayerIdx();
    before_street = view.getPlayerBetChipsCurrentStage(p);
    BetResult bb_check = view.collectBet(0);
    ASSERT_EQ(bb_check.bet_type, CHECK);
    EXPECT_EQ(view.getPlayerBetChipsCurrentStage(p) - before_street, 0);
    EXPECT_EQ(view.getVoluntaryActionHistory()[FLOP].back(), 0);

    p = view.getCurrentPlayerIdx();
    before_street = view.getPlayerBetChipsCurrentStage(p);
    BetResult sb_cbet = view.collectBet(8);
    ASSERT_EQ(sb_cbet.bet_type, BET);
    EXPECT_EQ(view.getPlayerBetChipsCurrentStage(p) - before_street, 8);
    EXPECT_EQ(view.getVoluntaryActionHistory()[FLOP].back(), 8);

    p = view.getCurrentPlayerIdx();
    before_street = view.getPlayerBetChipsCurrentStage(p);
    BetResult bb_checkraise = view.collectBet(24);
    ASSERT_EQ(bb_checkraise.bet_type, RAISE);
    EXPECT_EQ(view.getPlayerBetChipsCurrentStage(p) - before_street, 24);
    EXPECT_EQ(view.getVoluntaryActionHistory()[FLOP].back(), 24);
}
