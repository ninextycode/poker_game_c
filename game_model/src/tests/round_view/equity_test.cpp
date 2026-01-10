#include "game_model/hand_data/bet_type.h"
#include "game_model/round_view/round.h"
#include <gtest/gtest.h>

#include "test_utils.h"

// ============================================================================
// Equity Tests
// ============================================================================
class EquityTest : public ::testing::Test {};

TEST_F(EquityTest, ThreeWayAllInPreflop) {
    Round round({100, 50, 200}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();
    view.postBigBlind();

    view.collectBet(200);
    view.collectBet(99);
    view.collectBet(48);

    view.dealPlayerHands({
        {Card::cardStringToIndex("As"), Card::cardStringToIndex("Ks")},
        {Card::cardStringToIndex("Kc"), Card::cardStringToIndex("Kd")},
        {Card::cardStringToIndex("Qc"), Card::cardStringToIndex("Qd")},
    });

    vector<double> equity = view.getExpectedStack();

    ASSERT_EQ(equity.size(), 3);
    EXPECT_NEAR(equity[0], 90.39, 1e-2);
    EXPECT_NEAR(equity[1], 80.16, 1e-2);
    EXPECT_NEAR(equity[2], 179.45, 1e-2);    
    EXPECT_NEAR(equity[0] + equity[1] + equity[2], 350, 1e-6);
}


TEST_F(EquityTest, AKvsKKPreflop) {
    Round round({50, 50}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();
    view.postBigBlind();

    view.collectBet(49);
    view.collectBet(48);

    view.dealPlayerHands({
        {Card::cardStringToIndex("Ah"), Card::cardStringToIndex("Kh")},
        {Card::cardStringToIndex("Ks"), Card::cardStringToIndex("Kc")},
    });

    vector<double> equity = view.getExpectedStack();
    ASSERT_EQ(equity.size(), 2);
    EXPECT_NEAR(equity[0], 34.10, 1e-2);
    EXPECT_NEAR(equity[1], 65.89, 1e-2);
    EXPECT_NEAR(equity[0] + equity[1], 100, 1e-6);
}

TEST_F(EquityTest, AKvsKKDifferentStacksPreflopAllInCall) {
    Round round({50, 100}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();
    view.postBigBlind();

    view.collectBet(49);
    view.collectBet(48);

    view.dealPlayerHands({
        {Card::cardStringToIndex("Ah"), Card::cardStringToIndex("Kh")},
        {Card::cardStringToIndex("Ks"), Card::cardStringToIndex("Kc")},
    });

    vector<double> equity = view.getExpectedStack();
    ASSERT_EQ(equity.size(), 2);
    EXPECT_NEAR(equity[0], 34.10, 1e-2);
    EXPECT_NEAR(equity[1], 50 + 65.89, 1e-2);
    EXPECT_NEAR(equity[0] + equity[1], 150, 1e-6);

    vector<double> equity_change = view.getExpectedStackChange();
    ASSERT_EQ(equity_change.size(), 2);
    EXPECT_NEAR(equity_change[0], 34.10 - 50, 1e-2);
    EXPECT_NEAR(equity_change[1], 65.89 - 50, 1e-2);
    EXPECT_NEAR(equity_change[0] + equity_change[1], 0, 1e-6);
}

TEST_F(EquityTest, AKvsKKDifferentStacksPreflopAllInAllIn) {
    Round round({50, 100}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();  // player 1 posts 1
    view.postBigBlind();    // player 0 posts 2

    ASSERT_EQ(view.collectBet(99).bet_type, ALLIN_RAISE);  // player 1 allin
    ASSERT_EQ(view.collectBet(48).bet_type, ALLIN_CALL);   // player 0 allin

    view.dealPlayerHands({
        {Card::cardStringToIndex("Ah"), Card::cardStringToIndex("Kh")},
        {Card::cardStringToIndex("Ks"), Card::cardStringToIndex("Kc")},
    });

    vector<double> equity = view.getExpectedStack();
    ASSERT_EQ(equity.size(), 2);
    EXPECT_NEAR(equity[0], 34.10, 1e-2);
    EXPECT_NEAR(equity[1], 50 + 65.89, 1e-2);
    EXPECT_NEAR(equity[0] + equity[1], 150, 1e-6);

    vector<double> equity_change = view.getExpectedStackChange();
    ASSERT_EQ(equity_change.size(), 2);
    EXPECT_NEAR(equity_change[0], 34.10 - 50, 1e-2);
    EXPECT_NEAR(equity_change[1], 65.89 - 50, 1e-2);
    EXPECT_NEAR(equity_change[0] + equity_change[1], 0, 1e-6);
}


TEST_F(EquityTest, AKvsKKShowdown) {
    Round round({100, 100}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();
    view.postBigBlind();

    view.collectBet(99);
    view.collectBet(98);

    view.dealPlayerHands({
        {Card::cardStringToIndex("Ah"), Card::cardStringToIndex("Ac")},
        {Card::cardStringToIndex("Kh"), Card::cardStringToIndex("Kc")},
    });

    view.advanceToFlop(
        Card::cardStringToIndex("2h"),
        Card::cardStringToIndex("3d"),
        Card::cardStringToIndex("4c")
    );

    view.advanceToTurn(Card::cardStringToIndex("6s"));

    view.advanceToRiver(Card::cardStringToIndex("8h"));
    view.advanceToShowdown();

    vector<double> equity = view.getExpectedStack();
    
    view.distributeWinnings();

    vector<int> stacks = view.getPlayerStacks();

    EXPECT_NEAR(stacks[0], equity[0], 1e-6);
    EXPECT_NEAR(stacks[1], equity[1], 1e-6);
}


TEST_F(EquityTest, SidePotTurn) {
    Round round({100, 100, 50}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();
    view.postBigBlind();

    view.collectBet(50);
    EXPECT_FALSE(view.onlyCallOrFold());
    view.collectBet(99);
    EXPECT_FALSE(view.onlyCallOrFold());
    view.collectBet(98);

    // second player is leading with 3-flush
    // last player has a change to win main pot with full-house
    // all can share if high flush or straight-flush completes on the board
    view.dealPlayerHands({
        {Card::cardStringToIndex("2s"), Card::cardStringToIndex("2c")},
        {Card::cardStringToIndex("3s"), Card::cardStringToIndex("3c")},
        {Card::cardStringToIndex("Tc"), Card::cardStringToIndex("Td")}
    });

    view.advanceToFlop(
        Card::cardStringToIndex("Ks"),
        Card::cardStringToIndex("Qs"),
        Card::cardStringToIndex("Js")
    );

    view.advanceToTurn(Card::cardStringToIndex("Ts"));


    vector<double> equity = view.getExpectedStack();

    ASSERT_EQ(equity.size(), 3);
    EXPECT_NEAR(equity[0], 16.29, 1e-2);
    EXPECT_NEAR(equity[1], 189.66, 1e-2);
    EXPECT_NEAR(equity[2], 44.05, 1e-2);
    EXPECT_NEAR(equity[0] + equity[1] + equity[2], 250, 1e-6);
}



TEST_F(EquityTest, SidePotFlop) {
    Round round({100, 100, 50}, 1, 2);
    RoundView& view = round.view();

    view.postSmallBlind();
    view.postBigBlind();

    view.collectBet(50);
    EXPECT_FALSE(view.onlyCallOrFold());
    view.collectBet(99);
    EXPECT_FALSE(view.onlyCallOrFold());
    view.collectBet(98);
        
    // third player is leading with top pair in main pot
    // first player has a change to share main pot with A-pair if his 2-low kicker doesn't play
    // first player is leading with top pair in side pot
    // second player has straight and set draws
    view.dealPlayerHands({
        {Card::cardStringToIndex("As"), Card::cardStringToIndex("2c")},
        {Card::cardStringToIndex("Ks"), Card::cardStringToIndex("Kc")},
        {Card::cardStringToIndex("Ac"), Card::cardStringToIndex("7s")}
    });

    view.advanceToFlop(
        Card::cardStringToIndex("Ah"),
        Card::cardStringToIndex("Qs"),
        Card::cardStringToIndex("Jc")
    );


    vector<double> equity = view.getExpectedStack();

    ASSERT_EQ(equity.size(), 3);
    EXPECT_NEAR(equity[0], 122.29, 1e-2);
    EXPECT_NEAR(equity[1], 63.23, 1e-2);
    EXPECT_NEAR(equity[2], 64.48, 1e-2);
    EXPECT_NEAR(equity[0] + equity[1] + equity[2], 250, 1e-6);
}



