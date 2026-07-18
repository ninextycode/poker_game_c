#include "solver/round_cards/equity_calc.h"

#include "hand_data/card.h"

#include <gtest/gtest.h>
#include <array>
#include <vector>

/*
    This file checks that EquityCalc’s span-only API still works
    when callers pass other contiguous containers (vector, C array)
    that implicitly convert to span.
*/

using namespace std;

namespace {

Hand handFromCards(uint8_t c0, uint8_t c1) {
    return Hand(c0, c1);
}

void expectNear(double actual, double expected, double tol = 1e-9) {
    EXPECT_NEAR(actual, expected, tol);
}

}  // namespace

class EquityCalcSpanTest : public ::testing::Test {
protected:
    static void SetUpTestSuite() {
        EquityCalc::initialize(nullopt, nullopt, nullopt);
    }
};

TEST_F(EquityCalcSpanTest, FirstPlayerAcceptsVectorCommunityCards) {
    const EquityCalc& calc = EquityCalc::instance();
    const Hand hand_1 = handFromCards(
        Card::cardStringToIndex("As"), Card::cardStringToIndex("Ks")
    );
    const Hand hand_2 = handFromCards(
        Card::cardStringToIndex("Qh"), Card::cardStringToIndex("Jh")
    );

    expectNear(
        calc.calculateEquityFirstPlayer(hand_1, hand_2, span<const uint8_t>{}),
        calc.calculateEquityFirstPlayer(hand_1, hand_2, vector<uint8_t>{})
    );

    const vector<uint8_t> flop = {
        Card::cardStringToIndex("2c"),
        Card::cardStringToIndex("3d"),
        Card::cardStringToIndex("4h"),
    };
    expectNear(
        calc.calculateEquityFirstPlayer(hand_1, hand_2, span(flop)),
        calc.calculateEquityFirstPlayer(hand_1, hand_2, flop)
    );

    vector<uint8_t> turn = flop;
    turn.push_back(Card::cardStringToIndex("5s"));
    expectNear(
        calc.calculateEquityFirstPlayer(hand_1, hand_2, span(turn)),
        calc.calculateEquityFirstPlayer(hand_1, hand_2, turn)
    );

    vector<uint8_t> river = turn;
    river.push_back(Card::cardStringToIndex("6c"));
    expectNear(
        calc.calculateEquityRiverFirstPlayer(hand_1, hand_2, span(river)),
        calc.calculateEquityRiverFirstPlayer(hand_1, hand_2, river)
    );
}

TEST_F(EquityCalcSpanTest, MultiPlayerAcceptsVectorHandsAndBoard) {
    const EquityCalc& calc = EquityCalc::instance();
    const vector<Hand> hands = {
        handFromCards(Card::cardStringToIndex("As"), Card::cardStringToIndex("Ks")),
        handFromCards(Card::cardStringToIndex("Qh"), Card::cardStringToIndex("Jh")),
        handFromCards(Card::cardStringToIndex("Tc"), Card::cardStringToIndex("9c")),
    };

    const vector<uint8_t> flop = {
        Card::cardStringToIndex("2c"),
        Card::cardStringToIndex("3d"),
        Card::cardStringToIndex("4h"),
    };
    const vector<double> via_span = calc.calculateEquity(span(hands), span(flop));
    const vector<double> via_vector = calc.calculateEquity(hands, flop);

    ASSERT_EQ(via_vector.size(), via_span.size());
    for (size_t i = 0; i < via_vector.size(); ++i) {
        expectNear(via_vector[i], via_span[i]);
    }
}

TEST_F(EquityCalcSpanTest, HeadsUpArrayAndVectorHandsMatch) {
    const EquityCalc& calc = EquityCalc::instance();
    const Hand hand_1 = handFromCards(
        Card::cardStringToIndex("As"), Card::cardStringToIndex("Ks")
    );
    const Hand hand_2 = handFromCards(
        Card::cardStringToIndex("Qh"), Card::cardStringToIndex("Jh")
    );
    const Hand hu_hands[2] = {hand_1, hand_2};
    const vector<Hand> hu_hands_vec = {hand_1, hand_2};

    const vector<uint8_t> turn = {
        Card::cardStringToIndex("2c"),
        Card::cardStringToIndex("3d"),
        Card::cardStringToIndex("4h"),
        Card::cardStringToIndex("5s"),
    };

    const vector<double> via_array = calc.calculateEquity(hu_hands, span(turn));
    const vector<double> via_vector = calc.calculateEquity(hu_hands_vec, turn);

    ASSERT_EQ(via_vector.size(), 2u);
    expectNear(via_array[0], via_vector[0]);
    expectNear(via_array[1], via_vector[1]);
    expectNear(via_vector[0] + via_vector[1], 1.0, 1e-9);
}
