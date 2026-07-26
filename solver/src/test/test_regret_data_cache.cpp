#include "abstract/regret_data/regret_data.h"
#include "solver/serialization/serialization_utils.h"
#include "utils.h"

#include <gtest/gtest.h>
#include <vector>

using namespace std;

TEST(StrategyUtils, OutputBufferNormalizationMatchesReturningOverload) {
    vector<double> regrets{-2.0, 1.0, 3.0};
    vector<double> normalized{99.0, 99.0, 99.0, 99.0};

    strategy_utils::normalizeStrategy(regrets, normalized);

    EXPECT_EQ(normalized, strategy_utils::normalizeStrategy(regrets));
}

TEST(StrategyUtils, NormalizesTwoActionStrategy) {
    vector<double> strategy{2.0, 6.0};
    vector<double> normalized(2);

    strategy_utils::normalizeStrategy(strategy, normalized);

    EXPECT_EQ(normalized, vector<double>({0.25, 0.75}));
}

TEST(StrategyUtils, UsesUniformTwoActionStrategyForNonPositiveValues) {
    vector<double> strategy{-2.0, 0.0};
    vector<double> normalized(2);

    strategy_utils::normalizeStrategy(strategy, normalized);

    EXPECT_EQ(normalized, vector<double>({0.5, 0.5}));
}

TEST(StrategyUtils, NormalizesThreeActionStrategyWithNegativeRegret) {
    vector<double> strategy{-4.0, 2.0, 6.0};
    vector<double> normalized(3);

    strategy_utils::normalizeStrategy(strategy, normalized);

    EXPECT_EQ(normalized, vector<double>({0.0, 0.25, 0.75}));
}

TEST(StrategyUtils, NormalizesDynamicStrategy) {
    vector<double> strategy{-5.0, 1.0, 3.0, 0.0};
    vector<double> normalized(4);

    strategy_utils::normalizeStrategy(strategy, normalized);

    EXPECT_EQ(normalized, vector<double>({0.0, 0.25, 0.75, 0.0}));
}

TEST(StrategyUtils, FixedStrategyNormalizationSupportsAliasedSpans) {
    vector<double> strategy{-4.0, 2.0, 6.0};

    strategy_utils::normalizeStrategy(
        span<const double>(strategy), span<double>(strategy)
    );

    EXPECT_EQ(strategy, vector<double>({0.0, 0.25, 0.75}));
}

TEST(StrategyUtils, UniformStrategyFillsCallerBuffer) {
    vector<double> strategy{99.0};

    strategy_utils::assignUniformStrategy(4, strategy);

    EXPECT_EQ(strategy, vector<double>({0.25, 0.25, 0.25, 0.25}));
}

TEST(RegretData, RegretStrategyReflectsLatestDelta) {
    RegretData data(3);
    data.accumulateRegretDelta({1.0, 0.0, 0.0});

    const vector<double> strategy_before = data.getRegretSumStrategy();

    vector<double> regret_delta(3, 0.0);
    regret_delta[0] = -0.5;
    regret_delta[1] = 2.0;
    data.accumulateRegretDelta(regret_delta);

    const vector<double> strategy_after = data.getRegretSumStrategy();

    EXPECT_NE(strategy_before, strategy_after);
    EXPECT_GT(strategy_after[1], strategy_before[1]);
    EXPECT_LT(strategy_after[0], strategy_before[0]);
}

TEST(RegretData, RegretDeltaDoesNotChangeCumulativeStrategy) {
    RegretData data(2);
    data.accumulateRegretDelta({1.0, 0.0});
    data.accumulateStrategyDelta({1.0, 0.0});

    const vector<double> cumulative_before = data.getCumulativeStrategy();

    vector<double> regret_delta(2, 0.0);
    regret_delta[1] = 3.0;
    data.accumulateRegretDelta(regret_delta);

    const vector<double> cumulative_after = data.getCumulativeStrategy();
    EXPECT_EQ(cumulative_before, cumulative_after);
}

TEST(RegretData, BinaryRoundTripPreservesAuthoritativeSums) {
    RegretData original({1.0, 2.0, 3.0}, {4.0, 5.0, 6.0});

    RegretData restored = SerializationUtils::deserializeRegretData(
        SerializationUtils::serializeRegretData(original)
    );

    EXPECT_EQ(restored.getRegretSum(), original.getRegretSum());
    EXPECT_EQ(
        restored.getCumulativeStrategyNotNorm(),
        original.getCumulativeStrategyNotNorm()
    );
}
