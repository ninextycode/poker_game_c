#include "solver/straregy_key/cards_cluster_key.h"

#include <gtest/gtest.h>

#include <array>
#include <vector>

using namespace std;

namespace {

CardsClusterKey makeKey(span<const uint32_t> clusters) {
    return CardsClusterKey(clusters);
}

CardsClusterKeyBytes makeKeyFromBits(__uint128_t bits) {
    return CardsClusterKeyBytes(bits);
}

void expectClustersEqual(
    const CardsClusterKey& key,
    span<const uint32_t> expected_clusters
) {
    ASSERT_EQ(key.size(), expected_clusters.size());
    for (size_t i = 0; i < expected_clusters.size(); ++i) {
        EXPECT_EQ(key.getCluster(Stage(i)), expected_clusters[i]);
    }
}

}  // namespace

TEST(CardsClusterKeyTest, FixedStorageRoundTripLengths) {
    for (uint8_t n = 1; n <= N_BETTING_STAGES; ++n) {
        array<uint32_t, N_BETTING_STAGES> clusters{};
        for (uint8_t i = 0; i < n; ++i) {
            clusters[i] = 100 + i;
        }

        CardsClusterKey key(span<const uint32_t>(clusters.data(), n));
        vector<byte> bytes = key.serialize();
        CardsClusterKey restored = CardsClusterKey::deserialize(bytes);

        EXPECT_EQ(restored.size(), n);
        EXPECT_EQ(restored.stage(), Stage(n - 1));
        EXPECT_EQ(restored, key);
        expectClustersEqual(restored, span<const uint32_t>(clusters.data(), n));
    }
}

TEST(CardsClusterKeyTest, SerializeIsFixedWidth) {
    CardsClusterKey key(span<const uint32_t>(array<uint32_t, 4>{7, 11, 13, 17}.data(), 4));
    EXPECT_EQ(key.serialize().size(), 16u);
}

TEST(CardsClusterKeyTest, DefaultKeyHasZeroSizeAndRejectsAccess) {
    CardsClusterKey key;
    EXPECT_EQ(key.size(), 0u);
    EXPECT_THROW(key.stage(), invalid_argument);
    EXPECT_THROW(key.getCluster(PREFLOP), invalid_argument);
    EXPECT_THROW(key.getSubKey(PREFLOP), invalid_argument);
}

TEST(CardsClusterKeyTest, DefaultArrayKeyHasZeroSizeAndRejectsAccess) {
    CardsClusterKeyArray key;
    EXPECT_EQ(key.size(), 0u);
    EXPECT_THROW(key.stage(), invalid_argument);
    EXPECT_THROW(key.getCluster(PREFLOP), invalid_argument);
    EXPECT_THROW(key.getSubKey(PREFLOP), invalid_argument);
}

TEST(CardsClusterKeyTest, RejectsInvalidKeyBitsSize) {
    EXPECT_THROW(makeKeyFromBits(0), invalid_argument);
    EXPECT_THROW(makeKeyFromBits(5), invalid_argument);
    EXPECT_THROW(makeKeyFromBits(0xFFFF), invalid_argument);
}

TEST(CardsClusterKeyTest, RejectsNonZeroBitsOutsideObservedPrefix) {
    __uint128_t invalid_flop_key = 2;
    invalid_flop_key |= __uint128_t(42) << 16;
    invalid_flop_key |= __uint128_t(99) << 64;
    EXPECT_THROW(makeKeyFromBits(invalid_flop_key), invalid_argument);

    __uint128_t turn_with_padding = 3;
    turn_with_padding |= __uint128_t(1) << 16;
    turn_with_padding |= __uint128_t(2) << 32;
    turn_with_padding |= __uint128_t(3) << 64;
    turn_with_padding |= __uint128_t(1) << 127;
    EXPECT_THROW(makeKeyFromBits(turn_with_padding), invalid_argument);
}

TEST(CardsClusterKeyTest, GetClusterRejectsUnobservedStage) {
    CardsClusterKey flop_key = makeKey(
        span<const uint32_t>(array<uint32_t, 2>{10, 20}.data(), 2)
    );

    EXPECT_EQ(flop_key.getCluster(PREFLOP), 10u);
    EXPECT_EQ(flop_key.getCluster(FLOP), 20u);
    EXPECT_THROW(flop_key.getCluster(TURN), invalid_argument);
    EXPECT_THROW(flop_key.getCluster(RIVER), invalid_argument);
    EXPECT_THROW(flop_key.getCluster(SHOWDOWN), invalid_argument);
}

TEST(CardsClusterKeyTest, GetSubKeyMatchesDirectConstruction) {
    array<uint32_t, 4> clusters{11, 22, 33, 44};
    CardsClusterKey river_key = makeKey(clusters);

    for (Stage sub_stage = PREFLOP; sub_stage <= RIVER; sub_stage = Stage(sub_stage + 1)) {
        CardsClusterKey sub_key = river_key.getSubKey(sub_stage);
        size_t sub_size = size_t(sub_stage) + 1;
        CardsClusterKey direct_key = makeKey(
            span<const uint32_t>(clusters.data(), sub_size)
        );

        EXPECT_EQ(sub_key, direct_key) << "stage=" << int(sub_stage);
        expectClustersEqual(sub_key, span<const uint32_t>(clusters.data(), sub_size));
    }
}

TEST(CardsClusterKeyTest, DeserializeRejectsBadPayload) {
    vector<byte> too_small{byte{0}, byte{1}, byte{2}};
    vector<byte> too_large(17, byte{0});
    too_large[0] = byte{1};

    EXPECT_THROW(CardsClusterKey::deserialize(too_small), invalid_argument);
    EXPECT_THROW(CardsClusterKey::deserialize(too_large), invalid_argument);
}
