// Tests for utils::generateCombinations
#include <gtest/gtest.h>

#include "high_level_utils.h"

using utils::generateCombinations;

namespace {

TEST(GenerateCombinationsTest, ZeroNeededReturnsSingleEmptyCombo) {
	std::vector<std::vector<uint8_t>> combos;
	std::vector<uint8_t> deck{0, 1, 2};
	generateCombinations(combos, 0, {}, deck);
	ASSERT_EQ(combos.size(), 1u);
	EXPECT_TRUE(combos[0].empty());
}

TEST(GenerateCombinationsTest, NeedMoreThanDeckReturnsEmpty) {
	std::vector<std::vector<uint8_t>> combos;
	std::vector<uint8_t> deck{0, 1};
	generateCombinations(combos, 3, {}, deck);
	EXPECT_TRUE(combos.empty());
}

TEST(GenerateCombinationsTest, TwoFromThreeNoBurned) {
	std::vector<std::vector<uint8_t>> combos;
	std::vector<uint8_t> deck{0, 1, 2};
	generateCombinations(combos, 2, {}, deck);

	std::vector<std::vector<uint8_t>> expected{{0,1}, {0,2}, {1,2}};
	ASSERT_EQ(combos.size(), expected.size());
	EXPECT_EQ(combos, expected);
}

TEST(GenerateCombinationsTest, RespectsBurnedMaskIndices) {
	// Deck of 5, burn indices 1 and 3 -> available {0,2,4}
	std::vector<std::vector<uint8_t>> combos;
	std::vector<uint8_t> deck{0, 1, 2, 3, 4};
	std::vector<bool> burned{false, true, false, true, false};
	generateCombinations(combos, 2, burned, deck, 0);

	std::vector<std::vector<uint8_t>> expected{{0,2}, {0,4}, {2,4}};
	ASSERT_EQ(combos.size(), expected.size());
	EXPECT_EQ(combos, expected);
}

TEST(GenerateCombinationsTest, ShortBurnedMaskIsIgnoredBeyondSize) {
	// Burn only index 0 in a shorter mask; indices >= 1 are considered not burned
	std::vector<std::vector<uint8_t>> combos;
	std::vector<uint8_t> deck{0, 1, 2};
	std::vector<bool> burned{true};
	generateCombinations(combos, 2, burned, deck, 0);

	std::vector<std::vector<uint8_t>> expected{{1,2}}; // 0 is skipped
	ASSERT_EQ(combos.size(), expected.size());
	EXPECT_EQ(combos, expected);
}

TEST(GenerateCombinationsTest, CustomDeckOrderAndMask) {
	// Custom deck and burned mask aligned to deck indices
	std::vector<std::vector<uint8_t>> combos;
	std::vector<uint8_t> deck{10, 5, 7};
	std::vector<bool> burned{false, true, false}; // burn index 1 -> card 5
	generateCombinations(combos, 2, burned, deck, 0);

	std::vector<std::vector<uint8_t>> expected{{10,7}};
	ASSERT_EQ(combos.size(), expected.size());
	EXPECT_EQ(combos, expected);
}

TEST(GenerateCombinationsTest, SupportsPreseededCombinationAndStartIndex) {
	// Start with a pre-seeded partial combination and non-zero start index
	std::vector<std::vector<uint8_t>> combos;
	std::vector<uint8_t> deck{1, 2, 3, 4};
	std::vector<uint8_t> preseed{100};
	// Need 2 more cards to reach size 3, starting from index 1 (skip deck[0])
	generateCombinations(combos, 2, {}, deck, 1, preseed);

	std::vector<std::vector<uint8_t>> expected{{100,2,3}, {100,2,4}, {100,3,4}};
	ASSERT_EQ(combos.size(), expected.size());
	EXPECT_EQ(combos, expected);
}

} // namespace

