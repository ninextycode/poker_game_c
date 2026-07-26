#include "solver/round_cards/equity_calc.h"
#include "solver/mixed_cards_node/range_cards_data.h"
#include "solver/round_cards/equity_cache.h"
#include "solver/round_cards/hand_range.h"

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

TEST_F(EquityCalcSpanTest, PlayerIndexAcceptsVectorCommunityCards) {
    const EquityCalc& calc = EquityCalc::instance();
    const Hand hand_1 = handFromCards(
        Card::cardStringToIndex("As"), Card::cardStringToIndex("Ks")
    );
    const Hand hand_2 = handFromCards(
        Card::cardStringToIndex("Qh"), Card::cardStringToIndex("Jh")
    );
    const Hand hu_hands[2] = {hand_1, hand_2};

    expectNear(
        calc.getEquity(hu_hands, span<const uint8_t>{}, 0),
        calc.getEquity(hu_hands, vector<uint8_t>{}, 0)
    );

    const vector<uint8_t> flop = {
        Card::cardStringToIndex("2c"),
        Card::cardStringToIndex("3d"),
        Card::cardStringToIndex("4h"),
    };
    expectNear(
        calc.getEquity(hu_hands, span(flop), 0),
        calc.getEquity(hu_hands, flop, 0)
    );

    vector<uint8_t> turn = flop;
    turn.push_back(Card::cardStringToIndex("5s"));
    expectNear(
        calc.getEquity(hu_hands, span(turn), 0),
        calc.getEquity(hu_hands, turn, 0)
    );

    vector<uint8_t> river = turn;
    river.push_back(Card::cardStringToIndex("6c"));
    expectNear(
        calc.getEquity(hu_hands, span(river), 0),
        calc.getEquity(hu_hands, river, 0)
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
    const vector<double> via_span = calc.getEquity(span(hands), span(flop));
    const vector<double> via_vector = calc.getEquity(hands, flop);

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

    const vector<double> via_array = calc.getEquity(hu_hands, span(turn));
    const vector<double> via_vector = calc.getEquity(hu_hands_vec, turn);

    ASSERT_EQ(via_vector.size(), 2u);
    expectNear(via_array[0], via_vector[0]);
    expectNear(via_array[1], via_vector[1]);
    expectNear(via_vector[0] + via_vector[1], 1.0, 1e-9);
}

TEST_F(EquityCalcSpanTest, ScalarHuMatchesVectorReturningPaths) {
    const EquityCalc& calc = EquityCalc::instance();
    const Hand hand_1 = handFromCards(
        Card::cardStringToIndex("As"), Card::cardStringToIndex("Ks")
    );
    const Hand hand_2 = handFromCards(
        Card::cardStringToIndex("Qh"), Card::cardStringToIndex("Jh")
    );
    const vector<Hand> hu_hands_vec = {hand_1, hand_2};

    expectNear(
        calc.getEquity(hu_hands_vec, vector<uint8_t>{}, 0),
        calc.getEquity(hu_hands_vec, vector<uint8_t>{})[0]
    );

    const vector<uint8_t> flop = {
        Card::cardStringToIndex("2c"),
        Card::cardStringToIndex("3d"),
        Card::cardStringToIndex("4h"),
    };
    expectNear(
        calc.getEquity(hu_hands_vec, flop, 0),
        calc.getEquity(hu_hands_vec, flop)[0]
    );

    vector<uint8_t> turn = flop;
    turn.push_back(Card::cardStringToIndex("5s"));
    expectNear(
        calc.getEquity(hu_hands_vec, turn, 0),
        calc.getEquity(hu_hands_vec, turn)[0]
    );

    vector<uint8_t> river = turn;
    river.push_back(Card::cardStringToIndex("6c"));
    expectNear(
        calc.getEquity(hu_hands_vec, river, 0),
        calc.getEquity(hu_hands_vec, river)[0]
    );
}

TEST_F(EquityCalcSpanTest, PlayerIndexMatchesVectorReturningPath) {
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

    const vector<double> all_equities = calc.getEquity(hands, flop);
    for (size_t i = 0; i < hands.size(); ++i) {
        expectNear(calc.getEquity(hands, flop, i), all_equities[i]);
    }
}

TEST_F(EquityCalcSpanTest, getEquityIntoMatchesVectorReturningPath) {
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

    array<double, 3> buffer{};
    calc.getEquityInto(hands, span(flop), buffer);
    const vector<double> via_vector = calc.getEquity(hands, flop);

    for (size_t i = 0; i < via_vector.size(); ++i) {
        expectNear(buffer[i], via_vector[i]);
    }
}

TEST_F(EquityCalcSpanTest, TwoPlayerEquityMapFirstPlayerMatchesVectorPath) {
    mixed_cards::TwoPlayerEquityMap equity_map;
    const Hand hand_0 = handFromCards(
        Card::cardStringToIndex("As"), Card::cardStringToIndex("Ks")
    );
    const Hand hand_1 = handFromCards(
        Card::cardStringToIndex("Qh"), Card::cardStringToIndex("Jh")
    );
    const Hand hu_hands[2] = {hand_0, hand_1};
    const vector<uint8_t> river = {
        Card::cardStringToIndex("2c"),
        Card::cardStringToIndex("3d"),
        Card::cardStringToIndex("4h"),
        Card::cardStringToIndex("5s"),
        Card::cardStringToIndex("6c"),
    };

    expectNear(
        equity_map.getEquityFirstPlayer(hand_0, hand_1, river),
        equity_map.getEquity(hu_hands, river, 0)
    );
    expectNear(
        equity_map.getEquityFirstPlayer(hand_1, hand_0, river),
        equity_map.getEquity(hu_hands, river, 1)
    );
}

TEST_F(EquityCalcSpanTest, FirstPlayerEquityCacheFirstPlayerMatchesVectorPathOnRiver) {
    FirstPlayerEquityCache equity_cache;
    const Hand hand_0 = handFromCards(
        Card::cardStringToIndex("As"), Card::cardStringToIndex("Ks")
    );
    const Hand hand_1 = handFromCards(
        Card::cardStringToIndex("Qh"), Card::cardStringToIndex("Jh")
    );
    const Hand hu_hands[2] = {hand_0, hand_1};
    const vector<uint8_t> river = {
        Card::cardStringToIndex("2c"),
        Card::cardStringToIndex("3d"),
        Card::cardStringToIndex("4h"),
        Card::cardStringToIndex("5s"),
        Card::cardStringToIndex("6c"),
    };

    expectNear(
        equity_cache.getEquityFirstPlayer(hand_0, hand_1, river),
        equity_cache.getEquity(hu_hands, river, 0)
    );
    expectNear(
        equity_cache.getEquityFirstPlayer(hand_1, hand_0, river),
        equity_cache.getEquity(hu_hands, river, 1)
    );
}

TEST_F(EquityCalcSpanTest, PrecomputeWithFixedRiverSkipsCacheBuildAndRiverMatchesEquityCalc) {
    FirstPlayerEquityCache equity_cache;
    HandRange range0 = HandRange::createUnifromRange();
    HandRange range1 = HandRange::createUnifromRange();

    const Hand hand_0 = handFromCards(
        Card::cardStringToIndex("As"), Card::cardStringToIndex("Ks")
    );
    const Hand hand_1 = handFromCards(
        Card::cardStringToIndex("Qh"), Card::cardStringToIndex("Jh")
    );
    const Hand hu_hands[2] = {hand_0, hand_1};
    const vector<uint8_t> river = {
        Card::cardStringToIndex("2c"),
        Card::cardStringToIndex("3d"),
        Card::cardStringToIndex("4h"),
        Card::cardStringToIndex("5s"),
        Card::cardStringToIndex("6c"),
    };

    EXPECT_NO_THROW(
        equity_cache.precompute(range0, range1, river, Stage::PREFLOP, Stage::TURN)
    );

    const EquityCalc& calc = EquityCalc::instance();
    expectNear(
        equity_cache.getEquityFirstPlayer(hand_0, hand_1, river),
        calc.getEquity(hu_hands, river, 0)
    );
    expectNear(
        equity_cache.getEquity(hu_hands, river, 0),
        calc.getEquity(hu_hands, river, 0)
    );
}
