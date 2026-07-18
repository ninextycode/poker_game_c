#include <gtest/gtest.h>

#include "solver/round_cards/cards_data_interface.h"

#include <array>
#include <cstdint>
#include <span>
#include <vector>

using namespace std;

namespace {

class CountingCardsClusterKeyMap : public ICardsClusterKeyMap {
public:
    CardsClusterKey getClusterCardsKey(
        const Hand&,
        span<const uint8_t> community_cards
    ) const override {
        calls++;
        last_board_size = community_cards.size();
        vector<uint32_t> clusters;
        clusters.reserve(community_cards.size() == 0 ? 1 : size_t(stageFromNCommunityCards(community_cards.size())) + 1);
        for (size_t i = 0; i < clusters.capacity(); ++i) {
            clusters.push_back((i + 1) * 11);
        }
        return CardsClusterKey(clusters);
    }

    mutable int calls = 0;
    mutable size_t last_board_size = 0;
};

void expectStagePrefix(
    const optional<CardsClusterKey>& key,
    size_t expected_stage_idx
) {
    ASSERT_TRUE(key.has_value());
    // const span<const uint32_t> clusters = key->getClustersOnObservedStages();
    ASSERT_EQ(key->size(), expected_stage_idx + 1);
    for (size_t i = 0; i <= expected_stage_idx; ++i) {
        EXPECT_EQ(key->getCluster(Stage(i)), (i + 1) * 11);
    }
}

} // namespace

TEST(CardsDataInterfaceTest, BuildsAllStageKeysFromOneRiverKey) {
    CountingCardsClusterKeyMap key_map;
    Hand hand(0, 1);
    array<uint8_t, 5> board{2, 3, 4, 5, 6};

    ICardsClusterKeyMap::KeysByStages keys = key_map.getClusterCardsKeys(hand, board);

    EXPECT_EQ(key_map.calls, 1);
    EXPECT_EQ(key_map.last_board_size, 5);
    expectStagePrefix(keys.preflop_key, 0);
    expectStagePrefix(keys.flop_key, 1);
    expectStagePrefix(keys.turn_key, 2);
    expectStagePrefix(keys.river_key, 3);
}

TEST(CardsDataInterfaceTest, BuildsPartialStageRangeFromOneLookup) {
    CountingCardsClusterKeyMap key_map;
    Hand hand(0, 1);
    array<uint8_t, 5> board{2, 3, 4, 5, 6};

    ICardsClusterKeyMap::KeysByStages keys = key_map.getClusterCardsKeys(
        hand, board, Stage::FLOP, Stage::TURN
    );

    EXPECT_EQ(key_map.calls, 1);
    EXPECT_EQ(key_map.last_board_size, 4);
    EXPECT_FALSE(keys.preflop_key.has_value());
    expectStagePrefix(keys.flop_key, 1);
    expectStagePrefix(keys.turn_key, 2);
    EXPECT_FALSE(keys.river_key.has_value());
}
