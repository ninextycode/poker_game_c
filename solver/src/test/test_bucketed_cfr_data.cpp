#include "solver/mccfr/bucketed_cfr_data.h"
#include "solver/round_cards/cards_data_interface.h"
#include "solver/round_cards/hand_range.h"
#include "solver/straregy_key/action_history_key.h"
#include "solver/straregy_key/action_key_registry.h"
#include "solver/straregy_key/cards_cluster_key.h"
#include "solver/straregy_key/cards_key_registry.h"
#include "solver/straregy_key/strategy_key.h"

#include <gtest/gtest.h>

#include <array>
#include <memory>
#include <optional>
#include <span>
#include <vector>

using namespace std;
using hollow_mccfr::BucketedCFRData;
using hollow_mccfr::SKey;

namespace {

// Every hand on every board maps to the same single-cluster key,
// so each (stage, player) registry holds exactly one id.
class ConstantCardsClusterKeyMap : public ICardsClusterKeyMap {
public:
    static constexpr uint32_t cluster = 42;

    CardsClusterKey getClusterCardsKey(
        const Hand&, span<const uint8_t>
    ) const override {
        array<uint32_t, 1> clusters{cluster};
        return CardsClusterKey(span<const uint32_t>(clusters.data(), clusters.size()));
    }
};

CardsClusterKey constantCardsKey() {
    array<uint32_t, 1> clusters{ConstantCardsClusterKeyMap::cluster};
    return CardsClusterKey(span<const uint32_t>(clusters.data(), clusters.size()));
}

vector<optional<HandRange>> headsUpRanges() {
    vector<optional<HandRange>> ranges(2);
    HandRange p0;
    p0.setWeight(uint8_t(0), uint8_t(1), 1.0);
    HandRange p1;
    p1.setWeight(uint8_t(2), uint8_t(3), 1.0);
    ranges[0] = std::move(p0);
    ranges[1] = std::move(p1);
    return ranges;
}

}  // namespace

TEST(BucketedCFRDataTest, CombinedMapRoundTrip) {
    constexpr size_t n_actions = 3;
    constexpr int player = 0;

    RoundActions history;
    history[PREFLOP] = {100, -1};
    ActionHistoryKey action_key = ActionHistoryKey::fromRoundActions(history);

    ActionKeyRegistry action_registry;
    action_registry.getOrAddActionKeyId(action_key, n_actions, FLOP, player);

    vector<uint8_t> flop = {10, 11, 12};
    CardsKeyRegistry cards_registry = CardsKeyRegistry::buildRegistry(
        headsUpRanges(), make_shared<ConstantCardsClusterKeyMap>(), flop
    );
    ASSERT_EQ(cards_registry.size(FLOP, player), 1u);

    // export skips all-zero slots, so the slot must carry real values
    vector<double> regret_sum{1.0, 0.0, 2.5};
    vector<double> cum_strat{0.2, 0.3, 0.5};
    SKey combined_key(constantCardsKey(), action_key);

    StrategyRegretMap<SKey> original;
    original.emplace(combined_key, RegretData(regret_sum, cum_strat));

    BucketedCFRData cfr_data = BucketedCFRData::importFlatRegretMap(
        std::move(original), action_registry, cards_registry
    );
    EXPECT_EQ(cfr_data.numInfosets(), 1u);
    EXPECT_EQ(cfr_data.numNonZeroInfosets(), 1u);

    StrategyRegretMap<SKey> exported =
        cfr_data.buildFlatRegretMap(action_registry, cards_registry);

    ASSERT_EQ(exported.size(), 1u);
    auto it = exported.find(combined_key);
    ASSERT_NE(it, exported.end());
    EXPECT_EQ(it->second.getRegretSum(), regret_sum);
    EXPECT_EQ(it->second.getCumulativeStrategyNotNorm(), cum_strat);
}

TEST(BucketedCFRDataTest, ImportRejectsUnknownCardsKey) {
    RoundActions history;
    history[PREFLOP] = {100, -1};
    ActionHistoryKey action_key = ActionHistoryKey::fromRoundActions(history);

    ActionKeyRegistry action_registry;
    action_registry.getOrAddActionKeyId(action_key, 2, FLOP, 0);

    vector<uint8_t> flop = {10, 11, 12};
    CardsKeyRegistry cards_registry = CardsKeyRegistry::buildRegistry(
        headsUpRanges(), make_shared<ConstantCardsClusterKeyMap>(), flop
    );

    array<uint32_t, 1> other_cluster{7};
    CardsClusterKey unknown_key(span<const uint32_t>(other_cluster.data(), other_cluster.size()));

    StrategyRegretMap<SKey> original;
    original.emplace(SKey(unknown_key, action_key), RegretData(vector<double>{1.0, 1.0}, vector<double>{0.5, 0.5}));

    EXPECT_THROW(
        BucketedCFRData::importFlatRegretMap(std::move(original), action_registry, cards_registry),
        invalid_argument
    );
}

TEST(BucketedCFRDataTest, SameLayoutEmptyIsZeroWithSameShape) {
    RoundActions history;
    history[PREFLOP] = {100, -1};
    ActionHistoryKey action_key = ActionHistoryKey::fromRoundActions(history);

    ActionKeyRegistry action_registry;
    action_registry.getOrAddActionKeyId(action_key, 3, FLOP, 0);

    vector<uint8_t> flop = {10, 11, 12};
    CardsKeyRegistry cards_registry = CardsKeyRegistry::buildRegistry(
        headsUpRanges(), make_shared<ConstantCardsClusterKeyMap>(), flop
    );

    StrategyRegretMap<SKey> original;
    original.emplace(
        SKey(constantCardsKey(), action_key),
        RegretData(vector<double>{1.0, 2.0, 3.0}, vector<double>{0.1, 0.2, 0.7})
    );
    BucketedCFRData filled = BucketedCFRData::importFlatRegretMap(
        std::move(original), action_registry, cards_registry
    );
    BucketedCFRData empty = filled.sameLayoutEmpty();

    ASSERT_EQ(empty.actionBuckets().size(), filled.actionBuckets().size());
    EXPECT_EQ(empty.numInfosets(), filled.numInfosets());
    EXPECT_EQ(empty.numNonZeroInfosets(), 0u);
    EXPECT_EQ(
        empty.actionBuckets()[0].numActionOptions(),
        filled.actionBuckets()[0].numActionOptions()
    );
}
