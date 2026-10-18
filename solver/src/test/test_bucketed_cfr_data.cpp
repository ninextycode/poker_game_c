#include "solver/mccfr/bucketed_cfr_data.h"
#include "solver/straregy_key/action_history_key.h"
#include "solver/straregy_key/cards_cluster_key.h"
#include "solver/straregy_key/strategy_key.h"

#include <gtest/gtest.h>

using namespace std;
using hollow_mccfr::BucketedCFRData;
using hollow_mccfr::SKey;

/* 
disable while data refactor

TEST(BucketedCFRDataTest, CombinedMapRoundTrip) {
    RoundActions history;
    history[PREFLOP] = {100, -1};
    ActionHistoryKey action_key = ActionHistoryKey::fromRoundActions(history);

    ActionKeyRegistry registry;
    uint32_t action_id = registry.getOrAdduint32_t(action_key);
    BucketedCFRData cfr_data(std::move(registry));

    CardsClusterKey cards_key(span<const uint32_t>(array<uint32_t, 1>{42}.data(), 1));
    SKey combined_key(cards_key, action_key);

    StrategyRegretMap<SKey> original;
    original.emplace(combined_key, RegretData(3));

    cfr_data.importFlatRegretMap(std::move(original));
    StrategyRegretMap<SKey> exported = cfr_data.buildFlatRegretMap();

    ASSERT_EQ(exported.size(), 1u);
    auto it = exported.find(combined_key);
    ASSERT_NE(it, exported.end());
    EXPECT_EQ(it->second.getRegretSum().size(), 3u);
}
*/