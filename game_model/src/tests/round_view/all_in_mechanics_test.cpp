#include "hand_data/bet_type.h"
#include "round_view/round.h"
#include <gtest/gtest.h>

#include "test_utils.h"

// ============================================================================
// All-In Mechanics Tests
// ============================================================================
class AllInMechanicsTest : public ::testing::Test {};

// A short all-in raise does not reopen betting when the big blind only calls.
TEST_F(AllInMechanicsTest, ShortAllInRaiseBbCallsNoReopen) {
    Round round({150, 500, 500}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();
    view.postBigBlind();

    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);
    BetResult open_raise = view.collectBet(100);
    EXPECT_EQ(open_raise.bet_type, RAISE);

    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);
    BetResult short_allin = view.collectBet(149);
    EXPECT_EQ(short_allin.bet_type, ALLIN_RAISE);

    EXPECT_EQ(view.getCurrentPlayerIdx(), 1);
    EXPECT_FALSE(view.onlyCallOrFold()) << "big blind can reopen betting with a raise";
    BetResult bb_call = view.collectBet(148);
    EXPECT_EQ(bb_call.bet_type, CALL);

    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);
    EXPECT_EQ(view.getCurrentPlayerValueToCall(), 50);
    EXPECT_EQ(view.getMinRaiseTo(), -1);
    EXPECT_TRUE(view.onlyCallOrFold()) << "inital raiser can only call";
    BetResult raiser_call = view.collectBet(50);
    EXPECT_EQ(raiser_call.bet_type, CALL);

    ASSERT_TRUE(view.stageFinished());

    dealDeterministicHands(view, 0);
    advanceToShowdownWithDefaultBoard(view);

    view.distributeWinnings();
    std::vector<Pot<>> winning_pots = view.getWinningsPotsChips();
    ASSERT_EQ(winning_pots.size(), 1u);
    EXPECT_EQ(winning_pots[0].amount, 450);
    EXPECT_EQ(winning_pots[0].players, std::vector<int>({0}));

    EXPECT_EQ(view.getPlayerStacks(), std::vector<int>({450, 350, 350}));
}

// A short all-in raise allows the big blind to reopen with a full raise, giving callers action.
TEST_F(AllInMechanicsTest, ShortAllInRaiseBbRaisesReopensBetting) {
    Round round({150, 500, 500, 500}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();
    view.postBigBlind();
    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);

    BetResult open_raise = view.collectBet(100);
    EXPECT_EQ(open_raise.bet_type, RAISE);
    EXPECT_EQ(view.getCurrentPlayerIdx(), 3);

    BetResult call = view.collectBet(100);
    EXPECT_EQ(call.bet_type, CALL);
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);

    BetResult short_allin = view.collectBet(149);
    EXPECT_EQ(short_allin.bet_type, ALLIN_RAISE);
    EXPECT_EQ(view.getCurrentPlayerIdx(), 1);
    EXPECT_EQ(view.getMinRaiseTo(), 248);

    BetResult bb_raise = view.collectBet(248);
    EXPECT_EQ(bb_raise.bet_type, RAISE);
    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);

    BetResult c_call = view.collectBet(150);
    EXPECT_EQ(c_call.bet_type, CALL);
    EXPECT_EQ(view.getCurrentPlayerIdx(), 3);

    BetResult d_call = view.collectBet(150);
    EXPECT_EQ(d_call.bet_type, CALL);
    EXPECT_EQ(view.getCurrentPlayerIdx(), -1);
    ASSERT_TRUE(view.stageFinished());

    dealDeterministicHands(view, 0);
    advanceToShowdownWithDefaultBoard(view);
    view.distributeWinnings();

    std::vector<Pot<>> winning_pots = view.getWinningsPotsChips();
    ASSERT_EQ(winning_pots.size(), 2u);
    EXPECT_EQ(winning_pots[0].amount, 600);
    EXPECT_EQ(winning_pots[0].players, std::vector<int>({0}));
    EXPECT_EQ(winning_pots[1].amount, 300);
    EXPECT_EQ(winning_pots[1].players, std::vector<int>({1}));

    EXPECT_EQ(view.getPlayerStacks(), std::vector<int>({600, 550, 250, 250}));
}

// Two short all-ins do not reopen betting; last possible raiser can only call and action closes.
TEST_F(AllInMechanicsTest, TwoShortAllinsBettingNoReopen) {
    Round round({150, 200, 500, 500, 500}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();
    view.postBigBlind();

    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);
    BetResult c_call = view.collectBet(2);
    EXPECT_EQ(c_call.bet_type, CALL);

    EXPECT_EQ(view.getCurrentPlayerIdx(), 3);
    BetResult d_raise = view.collectBet(100);
    EXPECT_EQ(d_raise.bet_type, RAISE);

    EXPECT_EQ(view.getCurrentPlayerIdx(), 4);
    BetResult e_call = view.collectBet(100);
    EXPECT_EQ(e_call.bet_type, CALL);

    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);
    BetResult a_allin = view.collectBet(149);
    EXPECT_EQ(a_allin.bet_type, ALLIN_RAISE);

    EXPECT_EQ(view.getCurrentPlayerIdx(), 1);
    BetResult b_allin = view.collectBet(198);
    EXPECT_EQ(b_allin.bet_type, ALLIN_RAISE);

    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);
    EXPECT_EQ(view.getMinRaiseTo(), 298);
    EXPECT_FALSE(view.onlyCallOrFold());
    EXPECT_EQ(view.getCurrentPlayerValueToCall(), 198);
    BetResult c_call_200 = view.collectBet(198);
    EXPECT_EQ(c_call_200.bet_type, CALL);

    EXPECT_EQ(view.getCurrentPlayerIdx(), 3);
    EXPECT_TRUE(view.onlyCallOrFold());
    EXPECT_EQ(view.getCurrentPlayerValueToCall(), 100);
    BetResult original_raiser_call = view.collectBet(100);
    EXPECT_EQ(original_raiser_call.bet_type, CALL);

    EXPECT_EQ(view.getCurrentPlayerIdx(), 4);
    EXPECT_TRUE(view.onlyCallOrFold());
    EXPECT_EQ(view.getCurrentPlayerValueToCall(), 100);
    BetResult last_player_call = view.collectBet(100);
    EXPECT_EQ(last_player_call.bet_type, CALL);

    EXPECT_EQ(view.getCurrentPlayerIdx(), -1);
    ASSERT_TRUE(view.stageFinished());

    dealDeterministicHands(view, 0);
    advanceToShowdownWithDefaultBoard(view);
    view.distributeWinnings();

    std::vector<Pot<>> winning_pots = view.getWinningsPotsChips();
    ASSERT_EQ(winning_pots.size(), 2u);
    EXPECT_EQ(winning_pots[0].amount, 750);
    EXPECT_EQ(winning_pots[0].players, std::vector<int>({0}));
    EXPECT_EQ(winning_pots[1].amount, 200);
    EXPECT_EQ(winning_pots[1].players, std::vector<int>({1}));

    EXPECT_EQ(view.getPlayerStacks(), std::vector<int>({750, 200, 300, 300, 300}));
}

// Two short all-ins still allow C to reopen with a full raise to 298 and give D/E action.
TEST_F(AllInMechanicsTest, TwoShortAllinsCRaisesReopensBetting) {
    Round round({150, 200, 500, 500, 500}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();
    view.postBigBlind();
    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);

    BetResult c_call = view.collectBet(2);
    EXPECT_EQ(c_call.bet_type, CALL);
    EXPECT_EQ(view.getCurrentPlayerIdx(), 3);

    BetResult d_raise = view.collectBet(100);
    EXPECT_EQ(d_raise.bet_type, RAISE);
    EXPECT_EQ(view.getCurrentPlayerIdx(), 4);

    BetResult e_call = view.collectBet(100);
    EXPECT_EQ(e_call.bet_type, CALL);
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);

    BetResult a_allin = view.collectBet(149);
    EXPECT_EQ(a_allin.bet_type, ALLIN_RAISE);
    EXPECT_EQ(view.getCurrentPlayerIdx(), 1);

    BetResult b_allin = view.collectBet(198);
    EXPECT_EQ(b_allin.bet_type, ALLIN_RAISE);
    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);
    EXPECT_EQ(view.getMinRaiseTo(), 298);

    BetResult c_raise = view.collectBet(296);
    EXPECT_EQ(c_raise.bet_type, RAISE);
    EXPECT_EQ(view.getCurrentPlayerIdx(), 3);

    BetResult d_call = view.collectBet(198);
    EXPECT_EQ(d_call.bet_type, CALL);
    EXPECT_EQ(view.getCurrentPlayerIdx(), 4);

    BetResult e_call_298 = view.collectBet(198);
    EXPECT_EQ(e_call_298.bet_type, CALL);
    EXPECT_EQ(view.getCurrentPlayerIdx(), -1);
    ASSERT_TRUE(view.stageFinished());

    dealDeterministicHands(view, 0);
    advanceToShowdownWithDefaultBoard(view);
    view.distributeWinnings();

    std::vector<Pot<>> winning_pots = view.getWinningsPotsChips();
    ASSERT_EQ(winning_pots.size(), 3u);
    EXPECT_EQ(winning_pots[0].amount, 750);
    EXPECT_EQ(winning_pots[0].players, std::vector<int>({0}));
    EXPECT_EQ(winning_pots[1].amount, 200);
    EXPECT_EQ(winning_pots[1].players, std::vector<int>({1}));
    EXPECT_EQ(winning_pots[2].amount, 294);
    EXPECT_EQ(winning_pots[2].players, std::vector<int>({2}));

    EXPECT_EQ(view.getPlayerStacks(), std::vector<int>({750, 200, 496, 202, 202}));
}

// Three-way all-in preflop with showdown.
TEST_F(AllInMechanicsTest, ThreeWayPreflopAllinShowdown) {
    Round round({50, 100, 200}, 1, 2);  // Short, medium, big stacks
    RoundView& view = round.view();

    // Hands: Short has JJ, Medium has AKs, Big has QQ
    view.dealPlayerHand(0, {Card::cardStringToIndex("Jh"), Card::cardStringToIndex("Jd")});
    view.dealPlayerHand(1, {Card::cardStringToIndex("Ac"), Card::cardStringToIndex("Kc")});
    view.dealPlayerHand(2, {Card::cardStringToIndex("Qs"), Card::cardStringToIndex("Qd")});

    view.postSmallBlind();  // Player 0 posts 1
    view.postBigBlind();    // Player 1 posts 2

    // Big stack (player 2) opens to 6
    BetResult open = view.collectBet(6);
    EXPECT_EQ(open.bet_type, RAISE);

    // Short stack (player 0) shoves for 49 more (50 total)
    BetResult short_shove = view.collectBet(49);
    EXPECT_EQ(short_shove.bet_type, ALLIN_RAISE);

    // Medium stack (player 1) re-shoves for 98 more (100 total)
    BetResult medium_shove = view.collectBet(98);
    EXPECT_EQ(medium_shove.bet_type, ALLIN_RAISE);

    // Big stack calls (94 more to reach 100)
    BetResult big_call = view.collectBet(94);
    EXPECT_EQ(big_call.bet_type, CALL);
    ASSERT_TRUE(view.stageFinished());

    // Check pot structure
    std::vector<Pot<>> pots = view.getPotsChips();
    ASSERT_EQ(pots.size(), 2u);
    EXPECT_EQ(pots[0].amount, 150);  // Main pot (3 x 50)
    EXPECT_EQ(pots[0].players, std::vector<int>({0, 1, 2}));
    EXPECT_EQ(pots[1].amount, 100);  // Side pot (2 x 50)
    EXPECT_EQ(pots[1].players, std::vector<int>({1, 2}));

    // Run out board: 9s 8s 7s 6s 2h - straight for everyone, but QQ has flush
    view.advanceToFlop(
        Card::cardStringToIndex("9s"),
        Card::cardStringToIndex("8s"),
        Card::cardStringToIndex("7s")
    );
    view.advanceToTurn(Card::cardStringToIndex("6s"));
    view.advanceToRiver(Card::cardStringToIndex("2h"));
    view.advanceToShowdown();

    view.distributeWinnings();

    // QQ has flush (Qs high), beats AKs (Ac high flush), JJ has no spade
    std::vector<Pot<>> winning_pots = view.getWinningsPotsChips();
    ASSERT_EQ(winning_pots.size(), 2u);
    EXPECT_EQ(winning_pots[0].amount, 150);
    EXPECT_EQ(winning_pots[0].players, std::vector<int>({2}));  // QQ wins main
    EXPECT_EQ(winning_pots[1].amount, 100);
    EXPECT_EQ(winning_pots[1].players, std::vector<int>({2}));  // QQ wins side

    EXPECT_EQ(view.getPlayerStacks(), std::vector<int>({0, 0, 350}));
}

// Boundary case: all-in raise exactly equals the last full raise size => betting should reopen.
TEST_F(AllInMechanicsTest, AllInRaiseExactlyFullRaiseReopensBetting) {
    // 3-handed: SB=0, BB=1, first action=2
    // BB=2. Open to 100 => raise size 98. SB all-in to 198 => raise size 98 (full raise).
    Round round({198, 500, 500}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();
    view.postBigBlind();

    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);
    EXPECT_EQ(view.collectBet(100).bet_type, RAISE);

    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);
    EXPECT_EQ(view.collectBet(197).bet_type, ALLIN_RAISE); // to 198 total

    // BB allowed to reopen
    EXPECT_EQ(view.getCurrentPlayerIdx(), 1);
    EXPECT_FALSE(view.onlyCallOrFold());
    EXPECT_EQ(view.getMinRaiseTo(), 296); // 198 + 98

    // BB raises to 296 (posted 2, add 294)
    EXPECT_EQ(view.collectBet(294).bet_type, RAISE);

    // Initial raiser calls (296 - 100 = 196)
    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);
    EXPECT_EQ(view.getCurrentPlayerValueToCall(), 196);
    EXPECT_EQ(view.collectBet(196).bet_type, CALL);
    ASSERT_TRUE(view.stageFinished());

    // Pots should be: main 3*198=594, side 2*(296-198)=196
    std::vector<Pot<>> pots = view.getPotsChips();
    ASSERT_EQ(pots.size(), 2u);
    EXPECT_EQ(pots[0].amount, 594);
    EXPECT_EQ(pots[0].players, std::vector<int>({0, 1, 2}));
    EXPECT_EQ(pots[1].amount, 196);
    EXPECT_EQ(pots[1].players, std::vector<int>({1, 2}));

    dealDeterministicHandsAAFirst(view); // p0 AA (wins main on wheel), p1 KK beats p2 QQ for side
    advanceToShowdownWithDefaultBoard(view);
    view.distributeWinnings();

    EXPECT_EQ(view.getPlayerStacks(), std::vector<int>({594, 400, 204}));
}

// Short all-in call (insufficient to fully call) should be ALLIN_CALL and uncalled portion refunded.
TEST_F(AllInMechanicsTest, AllInCallWhenInsufficientRefundsUncalledPortion) {
    // 3-handed: SB=0 (100), BB=1 (30), UTG=2 (100)
    Round round({100, 30, 100}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();
    view.postBigBlind();

    // UTG raises to 40
    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);
    BetResult open_raise = view.collectBet(40);
    EXPECT_EQ(open_raise.bet_type, RAISE);

    // SB folds
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);
    EXPECT_EQ(view.collectBet(-1).bet_type, FOLD);

    // BB can only put 28 more (all-in call to total 30), cannot reach 40.
    EXPECT_EQ(view.getCurrentPlayerIdx(), 1);
    EXPECT_EQ(view.getPlayerStackChips(1), 28);
    BetResult short_call = view.collectBet(28);
    EXPECT_EQ(short_call.bet_type, ALLIN_CALL);
    ASSERT_TRUE(view.stageFinished());

    // Hands: BB has AA, UTG has KK -> BB should win the called portion; UTG should get uncalled refund.
    view.dealPlayerHand(0, {Card::cardStringToIndex("Qh"), Card::cardStringToIndex("Qd")}); // folded
    view.dealPlayerHand(1, {Card::cardStringToIndex("As"), Card::cardStringToIndex("Ad")}); // BB
    view.dealPlayerHand(2, {Card::cardStringToIndex("Ks"), Card::cardStringToIndex("Kd")}); // UTG

    advanceToShowdownWithDefaultBoard(view);
    view.distributeWinnings();

    // Called amount should be: SB dead 1 + BB 30 + UTG 30 = 61 in the contested pot.
    // UTG's uncalled 10 should be refunded; stacks should sum to 230.
    auto stacks = view.getPlayerStacks();
    EXPECT_EQ(sumStacks(stacks), 230);

    // SB folded after posting 1 => 99
    EXPECT_EQ(stacks[0], 99);

    // BB wins the contested pot => ends with 61 (all-in from 30)
    EXPECT_EQ(stacks[1], 61);

    // UTG started 100, put in 40, got 10 back, lost 30 => 70
    EXPECT_EQ(stacks[2], 70);
}

// Uncalled raise portion should be refunded when everyone folds to a raise (postflop).
TEST_F(AllInMechanicsTest, UncalledHugeRaisePortionRefundedOnFold) {
    Round round({500, 500}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind(); // player 1 posts 1
    view.postBigBlind();   // player 0 posts 2

    // SB raises to 6
    EXPECT_EQ(view.getCurrentPlayerIdx(), 1);
    EXPECT_EQ(view.collectBet(5).bet_type, RAISE);

    // BB calls
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);
    EXPECT_EQ(view.collectBet(4).bet_type, CALL);
    ASSERT_TRUE(view.stageFinished());

    // Flop: arbitrary
    view.advanceToFlop(
        Card::cardStringToIndex("Ks"),
        Card::cardStringToIndex("7d"),
        Card::cardStringToIndex("2c")
    );

    // BB checks
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);
    EXPECT_EQ(view.collectBet(0).bet_type, CHECK);

    // SB bets 10
    EXPECT_EQ(view.getCurrentPlayerIdx(), 1);
    EXPECT_EQ(view.collectBet(10).bet_type, BET);

    // BB raises huge to 200 total (puts 200 now)
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);
    EXPECT_EQ(view.collectBet(200).bet_type, RAISE);

    // SB folds
    EXPECT_EQ(view.getCurrentPlayerIdx(), 1);
    EXPECT_EQ(view.collectBet(-1).bet_type, FOLD);
    EXPECT_TRUE(view.roundFinished());

    view.distributeWinnings();

    // Preflop pot = 12. Flop: SB bet 10 + BB call portion 10 + BB refund 190 
    // => Total 12 + 10 + 10 + 190 = 32 + 190 = 222.
    // BB should NOT be forced to leave the uncalled raise amount in the pot.
    auto winning_pots = view.getWinningsPotsChips();
    ASSERT_EQ(winning_pots.size(), 2u);  // main pot and uncalled amount pot
    EXPECT_EQ(winning_pots[0].amount, 32);
    EXPECT_EQ(winning_pots[0].players, std::vector<int>({0}));
    EXPECT_EQ(winning_pots[1].amount, 190);
    EXPECT_EQ(winning_pots[1].players, std::vector<int>({0}));

    EXPECT_EQ(view.getPlayerStacks(), std::vector<int>({516, 484}));
}

TEST_F(AllInMechanicsTest, AllActivePlayersAllInRunoutToShowdown) {
    Round round({5, 5}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind(); // p1 posts 1
    view.postBigBlind();   // p0 posts 2

    // SB all-in to 5 total (posted 1, add 4)
    EXPECT_EQ(view.getCurrentPlayerIdx(), 1);
    EXPECT_EQ(view.collectBet(4).bet_type, ALLIN_RAISE);

    // BB calls all-in (posted 2, add 3)
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);
    EXPECT_EQ(view.collectBet(3).bet_type, ALLIN_CALL);

    EXPECT_TRUE(view.stageFinished());
    EXPECT_TRUE(view.allActivePlayersAreAllin());

    dealDeterministicHandsAAFirst(view); // p0 AA wins
    advanceToShowdownWithDefaultBoard(view);
    view.distributeWinnings();

    EXPECT_EQ(view.getPlayerStacks(), std::vector<int>({10, 0}));
}

// Short all-in raise that is less than min-raise should NOT reopen betting for prior raiser.
TEST_F(AllInMechanicsTest, TinyAllInRaiseDoesNotReopenForInitialRaiser) {
    // 3-handed: SB=0 is short (13), BB=1, UTG=2
    Round round({13, 200, 200}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();
    view.postBigBlind();

    // UTG opens to 10
    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);
    EXPECT_EQ(view.collectBet(10).bet_type, RAISE);

    // SB can only all-in to 13 total (posted 1, add 12) -> short raise (+3)
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);
    BetResult tiny_allin = view.collectBet(12);
    EXPECT_EQ(tiny_allin.bet_type, ALLIN_RAISE);

    // BB calls to 13 (posted 2, add 11)
    EXPECT_EQ(view.getCurrentPlayerIdx(), 1);
    EXPECT_EQ(view.collectBet(11).bet_type, CALL);

    // Back to UTG: should be only call/fold for 3; no raising.
    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);
    EXPECT_EQ(view.getCurrentPlayerValueToCall(), 3);
    EXPECT_TRUE(view.onlyCallOrFold());
    EXPECT_EQ(view.getMinRaiseTo(), -1);

    int stack_before = view.getPlayerStackChips(2);
    EXPECT_EQ(view.collectBet(20).bet_type, WRONG_VALUE);
    EXPECT_EQ(view.getPlayerStackChips(2), stack_before);

    EXPECT_EQ(view.collectBet(3).bet_type, CALL);
    ASSERT_TRUE(view.stageFinished());
}

// This test verifies that a short all-in raise that doesn't meet the minimum raise
// requirement does NOT reopen betting for the original raiser.
// Scenario: UTG raises to 10 (+8 from BB), SB all-in to 6 (+4 from BB, less than +8 required)
// Expected: BB can still raise, but if BB just calls, UTG can only call/fold (no re-raise)
TEST_F(AllInMechanicsTest, MinRaiseAfterShortAllInLessThanOriginal) {
    Round round({6, 100, 100}, 1, 2);  // SB has only 6 chips
    RoundView& view = round.view();
    
    view.postSmallBlind();  // SB posts 1, has 5 left
    view.postBigBlind();    // BB posts 2, has 98 left
    
    // UTG raises to 10 (raise size = 8)
    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);
    BetResult raise = view.collectBet(10);
    EXPECT_EQ(raise.bet_type, RAISE);
    EXPECT_EQ(view.getMinRaiseTo(), 18);  // 10 + 8
    
    // SB all-in for 6 total (only has 5 chips left, so 1+5=6 total)
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);
    BetResult allin = view.collectBet(5);  // All remaining chips
    EXPECT_EQ(allin.bet_type, ALLIN_CALL);
    EXPECT_EQ(view.getPlayerStackChips(0), 0);
    
    // BB faces the raise from BTN and the short all-in-call from SB
    // The short all-in-call of +4 (from 2 to 6) doesn't meet the min raise requirement of +8
    // So this shouldn't reopen betting for the original raiser
    EXPECT_EQ(view.getCurrentPlayerIdx(), 1);
    
    // BB can still re-raise if they want, min raise should be based on last full raise
    // Min raise to 18 (10 + 8) is still valid
    EXPECT_EQ(view.getMinRaiseTo(), 18);
    
    // Let's have BB just call to test that UTG then has limited options
    // 2 already posted, 4 more = 6 total - this is wrong
    // The call to be made is not to match SB allin, but to match the raise from BTN
    EXPECT_EQ(view.getCurrentPlayerIdx(), 1);
    EXPECT_EQ(view.collectBet(4).bet_type, WRONG_VALUE);
    BetResult bb_call = view.collectBet(8);
    EXPECT_EQ(bb_call.bet_type, CALL);

    EXPECT_TRUE(view.stageFinished());
}

TEST_F(AllInMechanicsTest, MinRaiseAfterMultipleShortAllIns) {
    Round round({15, 25, 100, 100}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();
    view.postBigBlind();

    // Player 2 raises to 10 (raise size = 8)
    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);
    view.collectBet(10);

    // Player 3 raises to 30 (raise size = 20)
    EXPECT_EQ(view.getCurrentPlayerIdx(), 3);
    view.collectBet(30);
    int initial_min_raise = view.getMinRaiseTo();
    EXPECT_EQ(initial_min_raise, 50);  // 30 + 20

    // Player 0 all-in for 15 (short)
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);
    view.collectBet(14);  // 1 already posted

    // Player 1 all-in for 25 (short)
    EXPECT_EQ(view.getCurrentPlayerIdx(), 1);
    view.collectBet(23);  // 2 already posted

    // Back to player 2 - min raise should still be 50 (based on last full raise)
    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);
    int min_raise_after_short = view.getMinRaiseTo();

    // Should still be 50 or disallowed (only call/fold)
    EXPECT_TRUE(min_raise_after_short == 50 || min_raise_after_short < 0);
}

TEST_F(AllInMechanicsTest, ExactMinimumRaiseAllowed) {
    Round round({100, 100, 100}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();
    view.postBigBlind();

    // UTG raises to exactly min raise (4 = BB * 2)
    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);
    BetResult min_raise = view.collectBet(4);
    EXPECT_EQ(min_raise.bet_type, RAISE);
    EXPECT_EQ(view.getValueToCall(), 4);
    EXPECT_EQ(view.getMinRaiseTo(), 6);  // 4 + 2 (original raise size)

    // SB re-raises to exactly min (6)
    EXPECT_EQ(view.getCurrentPlayerIdx(), 0);
    BetResult reraise = view.collectBet(5);  // 1 already posted
    EXPECT_EQ(reraise.bet_type, RAISE);
    EXPECT_EQ(view.getMinRaiseTo(), 8);  // 6 + 2
}

TEST_F(AllInMechanicsTest, RiverBetEveryoneFolds) {
    Round round({200, 200}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();  // Player 1 posts 1
    view.postBigBlind();    // Player 0 posts 2

    ASSERT_EQ(view.getCurrentPlayerIdx(), 1);
    ASSERT_EQ(view.collectBet(6).bet_type, RAISE);    // Player 1 (SB) raises to 1 + 6 = 7
    ASSERT_EQ(view.collectBet(5).bet_type, CALL);    // Player 0 (BB) calls to 7

    // Check down to river
    view.advanceToFlop(
        Card::cardStringToIndex("Ah"),
        Card::cardStringToIndex("Kd"),
        Card::cardStringToIndex("Qc")
    );
    view.collectBet(0);
    view.collectBet(0);

    view.advanceToTurn(Card::cardStringToIndex("Jh"));
    view.collectBet(0);
    view.collectBet(0);

    view.advanceToRiver(Card::cardStringToIndex("Th"));

    // BB bets big
    view.collectBet(0);
    view.collectBet(100);  // SB bets 100

    // BB folds
    view.collectBet(-1);

    EXPECT_TRUE(view.roundFinished());

    view.distributeWinnings();

    // Pot should be 14 (7+7 preflop)
    std::vector<Pot<>> winning_pots = view.getWinningsPotsChips();
    ASSERT_EQ(winning_pots.size(), 2);
    EXPECT_EQ(winning_pots[0].amount, 14);  // Preflop pot
    EXPECT_EQ(winning_pots[0].players, std::vector<int>({1}));
    EXPECT_EQ(winning_pots[1].amount, 100);  // Uncalled raise pot
    EXPECT_EQ(winning_pots[1].players, std::vector<int>({1}));

    // BB/BTN gets 14 chips and the uncalled raise portion back
    EXPECT_EQ(view.getPlayerStacks(), std::vector<int>({193, 207}));
}


TEST_F(AllInMechanicsTest, RiverBetPreemptiveFold) {
    Round round({200, 200}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();  // Player 1 posts 1
    view.postBigBlind();    // Player 0 posts 2

    ASSERT_EQ(view.getCurrentPlayerIdx(), 1);
    ASSERT_EQ(view.collectBet(6).bet_type, RAISE);    // Player 1 (SB) raises to 1 + 6 = 7
    ASSERT_EQ(view.collectBet(5).bet_type, CALL);    // Player 0 (BB) calls to 7

    // Check down to river
    view.advanceToFlop(
        Card::cardStringToIndex("Ah"),
        Card::cardStringToIndex("Kd"),
        Card::cardStringToIndex("Qc")
    );
    view.collectBet(0);
    view.collectBet(0);

    view.advanceToTurn(Card::cardStringToIndex("Jh"));
    view.collectBet(0);
    view.collectBet(0);

    view.advanceToRiver(Card::cardStringToIndex("Th"));

    // BB preemptively folds
    view.collectBet(-1);

    EXPECT_TRUE(view.roundFinished());

    view.distributeWinnings();

    // Pot should be 14 (7+7 preflop) and SB/UTG gets the uncalled raise portion back
    std::vector<Pot<>> winning_pots = view.getWinningsPotsChips();
    ASSERT_EQ(winning_pots.size(), 1);
    EXPECT_EQ(winning_pots[0].amount, 14);  // Preflop pot
    EXPECT_EQ(winning_pots[0].players, std::vector<int>({1}));

    EXPECT_EQ(view.getPlayerStacks(), std::vector<int>({193, 207}));
}


TEST_F(AllInMechanicsTest, PreflopRaiseEveryoneFoldsUncalledReturned) {
    Round round({100, 100, 100, 100}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();
    view.postBigBlind();

    view.collectBet(50);   // Player 2 raises to 50
    view.collectBet(-1);   // Player 3 folds
    view.collectBet(-1);   // Player 0 folds
    view.collectBet(-1);   // Player 1 folds

    EXPECT_TRUE(view.roundFinished());

    view.distributeWinnings();

    // Player 2 should win 3 chips (SB + BB)
    // The 48 extra chips should be returned
    std::vector<Pot<>> winning_pots = view.getWinningsPotsChips();
    ASSERT_EQ(winning_pots.size(), 2);
    EXPECT_EQ(winning_pots[0].amount, 5); // 1 + 2 + 2 from raise matching BB
    EXPECT_EQ(winning_pots[0].players, std::vector<int>({2}));
    EXPECT_EQ(winning_pots[1].amount, 48);
    EXPECT_EQ(winning_pots[1].players, std::vector<int>({2}));

    EXPECT_EQ(view.getPlayerStacks(), std::vector<int>({99, 98, 103, 100}));
}

TEST_F(AllInMechanicsTest, AllInBetPartiallyCalledRestReturned) {
    Round round({50, 200, 200}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();
    view.postBigBlind();

    view.collectBet(50);   // Player 2 raises to 50
    view.collectBet(49);   // Player 0 all-in to 50 (1 already in)
    view.collectBet(-1);   // Player 1 folds

    ASSERT_TRUE(view.stageFinished());

    dealDeterministicHands(view, 0);
    advanceToShowdownWithDefaultBoard(view);
    view.distributeWinnings();

    // Pot should be 50 + 50 + 2 (BB dead money) = 102
    std::vector<Pot<>> winning_pots = view.getWinningsPotsChips();
    ASSERT_EQ(winning_pots.size(), 1u);
    EXPECT_EQ(winning_pots[0].amount, 102);
}

TEST_F(AllInMechanicsTest, AllInsOnFlopTurnAndRiver) {
    Round round({100, 80, 60, 200}, 1, 2);
    RoundView& view = round.view();

    view.dealPlayerHand(0, {Card::cardStringToIndex("Ah"), Card::cardStringToIndex("Ad")});  // Best
    view.dealPlayerHand(1, {Card::cardStringToIndex("Kh"), Card::cardStringToIndex("Kd")});  // 2nd
    view.dealPlayerHand(2, {Card::cardStringToIndex("Qh"), Card::cardStringToIndex("Qd")});  // 3rd
    view.dealPlayerHand(3, {Card::cardStringToIndex("Jh"), Card::cardStringToIndex("Jd")});  // 4th

    view.postSmallBlind();
    view.postBigBlind();

    // Everyone calls preflop
    view.collectBet(2);    // Player 2 calls
    view.collectBet(2);    // Player 3 calls
    view.collectBet(1);    // Player 0 completes
    view.collectBet(0);    // Player 1 checks

    // Flop: Player 2 (shortest) all-in
    view.advanceToFlop(
        Card::cardStringToIndex("9c"),
        Card::cardStringToIndex("8c"),
        Card::cardStringToIndex("7c")
    );

    view.collectBet(0);    // Player 0 checks
    view.collectBet(0);    // Player 1 checks
    view.collectBet(58);   // Player 2 all-in for 58 (60-2)
    view.collectBet(58);   // Player 3 calls
    view.collectBet(58);   // Player 0 calls
    view.collectBet(58);   // Player 1 calls

    ASSERT_TRUE(view.stageFinished());

    // Turn: Player 1 all-in
    view.advanceToTurn(Card::cardStringToIndex("2d"));

    view.collectBet(0);    // Player 0 checks
    view.collectBet(20);   // Player 1 all-in for 20 (80-60 already in)
    view.collectBet(20);   // Player 3 calls
    view.collectBet(20);   // Player 0 calls

    ASSERT_TRUE(view.stageFinished());

    // River: Player 0 all-in
    view.advanceToRiver(Card::cardStringToIndex("3d"));

    view.collectBet(20);   // Player 0 all-in for 20 (100-80 already in)
    view.collectBet(20);   // Player 3 calls

    ASSERT_TRUE(view.stageFinished());

    view.advanceToShowdown();
    view.distributeWinnings();

    // Should have 3 pots:
    // Main: 60*4 = 240 -> Player 0 (AA)
    // Side 1: 20*3 = 60 -> Player 0 (AA)
    // Side 2: 20*2 = 40 -> Player 0 (AA)
    std::vector<Pot<>> winning_pots = view.getWinningsPotsChips();
    ASSERT_EQ(winning_pots.size(), 3u);

    EXPECT_EQ(winning_pots[0].amount, 240);
    EXPECT_EQ(winning_pots[0].players, std::vector<int>({0}));

    EXPECT_EQ(winning_pots[1].amount, 60);
    EXPECT_EQ(winning_pots[1].players, std::vector<int>({0}));

    EXPECT_EQ(winning_pots[2].amount, 40);
    EXPECT_EQ(winning_pots[2].players, std::vector<int>({0}));

    // Player 0 wins all: 240 + 60 + 40 = 340
    EXPECT_EQ(view.getPlayerStackChips(0), 340);
    EXPECT_EQ(sumStacks(view.getPlayerStacks()), 440);
}

TEST_F(AllInMechanicsTest, DifferentWinnersForDifferentPots) {
    Round round({50, 100, 200}, 1, 2);
    RoundView& view = round.view();

    // Player 0: weak hand (will win with river card)
    // Player 1: medium hand
    // Player 2: strong hand initially
    view.dealPlayerHand(0, {Card::cardStringToIndex("3h"), Card::cardStringToIndex("4h")});
    view.dealPlayerHand(1, {Card::cardStringToIndex("Kh"), Card::cardStringToIndex("Kd")});
    view.dealPlayerHand(2, {Card::cardStringToIndex("Ah"), Card::cardStringToIndex("Ad")});

    view.postSmallBlind();
    view.postBigBlind();

    view.collectBet(10);   // Player 2 raises
    view.collectBet(9);    // Player 0 calls (1 already in)
    view.collectBet(8);    // Player 1 calls (2 already in)

    // Flop: Player 0 all-in
    view.advanceToFlop(
        Card::cardStringToIndex("2h"),
        Card::cardStringToIndex("5h"),
        Card::cardStringToIndex("6h")
    );

    view.collectBet(40);   // Player 0 all-in
    view.collectBet(40);   // Player 1 calls
    view.collectBet(40);   // Player 2 calls

    // Turn: Player 1 all-in
    view.advanceToTurn(Card::cardStringToIndex("7c"));

    view.collectBet(50);   // Player 1 all-in
    view.collectBet(50);   // Player 2 calls

    // River completes player 0's straight flush
    view.advanceToRiver(Card::cardStringToIndex("8h"));

    view.advanceToShowdown();
    view.distributeWinnings();

    // Main pot: 50*3 = 150 -> Player 0 (straight flush)
    // Side pot: 50*2 = 100 -> Player 2 (aces, best of remaining)
    std::vector<Pot<>> winning_pots = view.getWinningsPotsChips();
    ASSERT_EQ(winning_pots.size(), 2u);

    EXPECT_EQ(winning_pots[0].amount, 150);
    EXPECT_EQ(winning_pots[0].players, std::vector<int>({0}));

    EXPECT_EQ(winning_pots[1].amount, 100);
    EXPECT_EQ(winning_pots[1].players, std::vector<int>({2}));

    EXPECT_EQ(view.getPlayerStackChips(0), 150);
    EXPECT_EQ(view.getPlayerStackChips(1), 0);
    EXPECT_EQ(view.getPlayerStackChips(2), 200);  // 200 - 100 + 100 = 200
}

TEST_F(AllInMechanicsTest, TwoIdenticalStacksAllInThirdWins) {
    Round round({50, 50, 100}, 1, 2);
    RoundView& view = round.view();

    view.dealPlayerHand(0, {Card::cardStringToIndex("Kh"), Card::cardStringToIndex("Kd")});
    view.dealPlayerHand(1, {Card::cardStringToIndex("Qh"), Card::cardStringToIndex("Qd")});
    view.dealPlayerHand(2, {Card::cardStringToIndex("Ah"), Card::cardStringToIndex("Ad")});

    view.postSmallBlind();
    view.postBigBlind();

    // All in preflop
    view.collectBet(50);   // Player 2 raises to 50
    view.collectBet(49);   // Player 0 all-in (1 already in)
    view.collectBet(48);   // Player 1 all-in (2 already in)

    ASSERT_TRUE(view.stageFinished());

    // Pots should be:
    // Main: 50*3 = 150 (all three players)
    // NO side pot (player 2 gets uncalled 0 chips back)
    std::vector<Pot<>> pots = view.getPotsChips();
    ASSERT_EQ(pots.size(), 1);
    EXPECT_EQ(pots[0].amount, 150);
    EXPECT_EQ(pots[0].players.size(), 3);

    advanceToShowdownWithDefaultBoard(view);
    view.distributeWinnings();

    std::vector<Pot<>> winning_pots = view.getWinningsPotsChips();
    ASSERT_EQ(winning_pots.size(), 1);
    EXPECT_EQ(winning_pots[0].amount, 150);
    EXPECT_EQ(winning_pots[0].players, std::vector<int>({2}));

    // Player 2 (AA) wins all
    EXPECT_EQ(view.getPlayerStackChips(2), 50 + 150);
    EXPECT_EQ(view.getPlayerStackChips(0), 0);
    EXPECT_EQ(view.getPlayerStackChips(1), 0);
}


TEST_F(AllInMechanicsTest, TwoIdenticalStacksThridLargestAllInThirdWins) {
    Round round({50, 50, 100}, 1, 2);
    RoundView& view = round.view();

    view.dealPlayerHand(0, {Card::cardStringToIndex("Kh"), Card::cardStringToIndex("Kd")});
    view.dealPlayerHand(1, {Card::cardStringToIndex("Qh"), Card::cardStringToIndex("Qd")});
    view.dealPlayerHand(2, {Card::cardStringToIndex("Ah"), Card::cardStringToIndex("Ad")});

    view.postSmallBlind();
    view.postBigBlind();

    // All in preflop
    view.collectBet(100);   // Player 2 raises to 100
    view.collectBet(49);   // Player 0 all-in (1 already in)
    view.collectBet(48);   // Player 1 all-in (2 already in)

    ASSERT_TRUE(view.stageFinished());

    // Pots should be:
    // Main: 50*3 = 150 (all three players)
    // NO side pot (player 2 gets uncalled 0 chips back)
    std::vector<Pot<>> pots = view.getPotsChips();
    ASSERT_EQ(pots.size(), 2);
    EXPECT_EQ(pots[0].amount, 150);
    EXPECT_EQ(pots[0].players, vector<int>({0, 1, 2}));

    EXPECT_EQ(pots[1].amount, 50);
    EXPECT_EQ(pots[1].players, vector<int>({2}));

    advanceToShowdownWithDefaultBoard(view);
    view.distributeWinnings();

    std::vector<Pot<>> winning_pots = view.getWinningsPotsChips();
    ASSERT_EQ(winning_pots.size(), 2);
    EXPECT_EQ(winning_pots[0].amount, 150);
    EXPECT_EQ(winning_pots[0].players, vector<int>({2}));
    EXPECT_EQ(winning_pots[1].amount, 50);
    EXPECT_EQ(winning_pots[1].players, vector<int>({2}));

    // Player 2 (AA) wins all
    EXPECT_EQ(view.getPlayerStackChips(2), 50 + 150);
    EXPECT_EQ(view.getPlayerStackChips(0), 0);
    EXPECT_EQ(view.getPlayerStackChips(1), 0);
}


TEST_F(AllInMechanicsTest, ThreeIdenticalStacksAllIn) {
    Round round({75, 75, 75}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();
    view.postBigBlind();

    // All in
    view.collectBet(75);   // Player 2 all-in
    view.collectBet(74);   // Player 0 all-in (1 in)
    view.collectBet(73);   // Player 1 all-in (2 in)

    ASSERT_TRUE(view.stageFinished());

    // Single pot of 225
    std::vector<Pot<>> pots = view.getPotsChips();
    ASSERT_EQ(pots.size(), 1u);
    EXPECT_EQ(pots[0].amount, 225);
    EXPECT_EQ(pots[0].players.size(), 3u);

    dealDeterministicHands(view, 0);
    advanceToShowdownWithDefaultBoard(view);
    view.distributeWinnings();

    EXPECT_EQ(view.getPlayerStackChips(0), 225);
    EXPECT_EQ(sumStacks(view.getPlayerStacks()), 225);
}

TEST_F(AllInMechanicsTest, ThreeShortAllInsInRow) {
    Round round({110, 115, 120, 500}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();
    view.postBigBlind();

    // Player 2 opens to 100
    EXPECT_EQ(view.collectBet(100).bet_type, RAISE);
    EXPECT_EQ(view.getMinRaiseTo(), 198);  // 100 + 98

    // Player 3 calls
    EXPECT_EQ(view.collectBet(100).bet_type, CALL);

    // Player 0 all-in to 110 (short raise of +10, doesn't reopen)
    EXPECT_EQ(view.collectBet(109).bet_type, ALLIN_RAISE);  // 1 already in

    // Player 1 all-in to 115 (short raise of +5, doesn't reopen)
    EXPECT_EQ(view.collectBet(113).bet_type, ALLIN_RAISE);  // 2 already in

    // Player 2 cannot raise-allin, only call-allin
    EXPECT_EQ(view.getCurrentPlayerIdx(), 2);
    EXPECT_TRUE(view.onlyCallOrFold());
    EXPECT_EQ(view.collectBet(15).bet_type, CALL);   // 15 to call

    // Back to player 3 - should only be able to call, not raise
    EXPECT_EQ(view.getCurrentPlayerIdx(), 3);
    EXPECT_TRUE(view.onlyCallOrFold());
    EXPECT_EQ(view.getMinRaiseTo(), -1);

    int to_call = view.getCurrentPlayerValueToCall();
    EXPECT_EQ(to_call, 15);
}
