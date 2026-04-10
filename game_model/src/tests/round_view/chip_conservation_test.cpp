#include "round_view/round.h"
#include <gtest/gtest.h>

#include "test_utils.h"

// ============================================================================
// Chip Conservation Tests
// ============================================================================
class ChipConservationTest : public ::testing::Test {};

TEST_F(ChipConservationTest, ComplexMultiwayHandPreservesChips) {
    Round round({100, 150, 200, 250, 300}, 1, 2);
    RoundView& view = round.view();

    int initial_total = sumStacks(view.getPlayerStacks());
    EXPECT_EQ(initial_total, 1000);

    view.postSmallBlind();
    view.postBigBlind();

    // Various preflop actions
    view.collectBet(10);
    view.collectBet(10);
    view.collectBet(10);
    view.collectBet(9);
    view.collectBet(8);


    ASSERT_TRUE(view.stageFinished());
    EXPECT_EQ(
        sumStacks(view.getPlayerStacks()) + sumStacks(view.getPlayerBetsChipsTotal()),
        1000
    );
    EXPECT_EQ(
        sumStacks(view.getPlayerStacks()),
        1000 - 1 - 2 - 10 - 10 - 10 - 9 - 8
    );
    
    // Flop actions
    view.advanceToFlop(
        Card::cardStringToIndex("Ah"),
        Card::cardStringToIndex("Kd"),
        Card::cardStringToIndex("Qc")
    );

    view.collectBet(20);
    view.collectBet(-1);  // Fold
    view.collectBet(20);
    view.collectBet(20);
    view.collectBet(20);

    EXPECT_EQ(
        sumStacks(view.getPlayerStacks()) + sumStacks(view.getPlayerBetsChipsTotal()),
        1000
    );
    EXPECT_EQ(
        sumStacks(view.getPlayerStacks()),
        1000 - 1 - 2 - 10 - 10 - 10 - 9 - 8 - 20 - 20 - 20 - 20
    );

    // Continue through showdown
    dealDeterministicHands(view, 0);
    view.advanceToTurn(Card::cardStringToIndex("Jh"));
    view.collectBet(0);
    view.collectBet(0);
    view.collectBet(0);
    view.collectBet(0);

    view.advanceToRiver(Card::cardStringToIndex("Th"));
    view.collectBet(0);
    view.collectBet(0);
    view.collectBet(0);
    view.collectBet(0);

    view.advanceToShowdown();
    view.distributeWinnings();

    // Final chip count must equal initial
    EXPECT_EQ(
        sumStacks(view.getPlayerStacks()),
        1000
    );
}

TEST_F(ChipConservationTest, AllInScenarioPreservesChips) {
    Round round({50, 100, 150, 200}, 1, 2);
    RoundView& view = round.view();

    int initial_total = sumStacks(view.getPlayerStacks());
    EXPECT_EQ(initial_total, 500);

    view.postSmallBlind();
    view.postBigBlind();

    // All in preflop
    view.collectBet(50);
    view.collectBet(50);
    view.collectBet(49);
    view.collectBet(48);

    EXPECT_EQ(
        sumStacks(view.getPlayerStacks()) + sumStacks(view.getPlayerBetsChipsTotal()),
        500
    );
    EXPECT_EQ(
        sumStacks(view.getPlayerStacks()),
        500 - 1 - 2 - 50 - 50 - 49 - 48
    );

    dealDeterministicHands(view, 3);
    advanceToShowdownWithDefaultBoard(view);
    view.distributeWinnings();

    EXPECT_EQ(
        sumStacks(view.getPlayerStacks()),
        500
    );
}
