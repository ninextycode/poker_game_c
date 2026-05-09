#include <gtest/gtest.h>

#include "solver/round_cards/hand_range.h"

#include <array>
#include <cstdint>
#include <stdexcept>

using namespace std;

namespace {

constexpr size_t kNumCombos = 1326;

} // namespace

TEST(HandRangeIndex, TableHasDistinctValidOrderedPairs) {
    array<bool, 52 * 52> seen_pair{};
    for (size_t idx = 0; idx < kNumCombos; ++idx) {
        const Hand h = hand_table::k_from1326_index_table[idx];
        ASSERT_LT(h[0], h[1]) << "idx=" << idx;
        ASSERT_LT(h[1], 52) << "idx=" << idx;
        const size_t key = static_cast<size_t>(h[0]) * 52u + static_cast<size_t>(h[1]);
        ASSERT_FALSE(seen_pair[key]) << "duplicate pair at idx=" << idx;
        seen_pair[key] = true;
    }
}

TEST(HandRangeIndex, TableIsLowMajorAscending) {
    for (size_t idx = 1; idx < kNumCombos; ++idx) {
        const Hand prev = hand_table::k_from1326_index_table[idx - 1];
        const Hand cur = hand_table::k_from1326_index_table[idx];
        const bool ordered =
            prev[0] < cur[0]
            || (prev[0] == cur[0] && prev[1] < cur[1]);
        ASSERT_TRUE(ordered)
            << "idx=" << idx
            << " prev=(" << int(prev[0]) << "," << int(prev[1]) << ")"
            << " cur=(" << int(cur[0]) << "," << int(cur[1]) << ")";
    }
}

TEST(HandRangeIndex, IndexToHandMatchesTable) {
    for (size_t idx = 0; idx < kNumCombos; ++idx) {
        const Hand analytical = HandRange::indexToHand(idx);
        const Hand tabulated = hand_table::k_from1326_index_table[idx];
        ASSERT_EQ(analytical[0], tabulated[0]) << "idx=" << idx;
        ASSERT_EQ(analytical[1], tabulated[1]) << "idx=" << idx;
    }
}

TEST(HandRangeIndex, HandToIndexInvertsTableForCanonicalOrder) {
    for (size_t idx = 0; idx < kNumCombos; ++idx) {
        const Hand h = hand_table::k_from1326_index_table[idx];
        EXPECT_EQ(HandRange::handToIndex(h[0], h[1]), idx);
        EXPECT_EQ(HandRange::handToIndex(h[1], h[0]), idx);
    }
}

TEST(HandRangeIndex, HandToIndexCoversEveryUnorderedPairExactlyOnce) {
    array<bool, kNumCombos> seen{};
    size_t seen_count = 0;
    for (uint8_t a = 0; a < 52; ++a) {
        for (uint8_t b = static_cast<uint8_t>(a + 1); b < 52; ++b) {
            const size_t idx = HandRange::handToIndex(a, b);
            ASSERT_LT(idx, kNumCombos);
            ASSERT_FALSE(seen[idx]) << "duplicate for (" << int(a) << "," << int(b) << ")";
            seen[idx] = true;
            ++seen_count;
        }
    }
    EXPECT_EQ(seen_count, kNumCombos);
}

TEST(HandRangeIndex, RoundTripIndexToHandToIndex) {
    for (size_t idx = 0; idx < kNumCombos; ++idx) {
        const Hand h = HandRange::indexToHand(idx);
        EXPECT_EQ(HandRange::handToIndex(h[0], h[1]), idx);
    }
}

TEST(HandRangeIndex, HandToIndexRejectsDuplicateCard) {
    for (uint8_t c = 0; c < 52; ++c) {
        EXPECT_THROW(HandRange::handToIndex(c, c), invalid_argument);
    }
}

TEST(HandRangeIndex, IndexToHandRejectsOutOfRange) {
    EXPECT_THROW(HandRange::indexToHand(kNumCombos), invalid_argument);
    EXPECT_THROW(HandRange::indexToHand(kNumCombos + 1), invalid_argument);
}
