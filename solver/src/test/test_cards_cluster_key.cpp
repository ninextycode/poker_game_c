#include "solver/straregy_key/cards_cluster_key.h"

#include <gtest/gtest.h>

#include <array>
#include <vector>

using namespace std;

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
        EXPECT_EQ(restored, key);
    }
}

TEST(CardsClusterKeyTest, SerializeIsFixedWidth) {
    CardsClusterKey key(span<const uint32_t>(array<uint32_t, 4>{7, 11, 13, 17}.data(), 4));
    EXPECT_EQ(key.serialize().size(), 16u);
}
