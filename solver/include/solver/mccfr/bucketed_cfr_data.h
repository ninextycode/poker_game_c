#pragma once

#include "abstract/regret_data/regret_data.h"
#include "gtl/phmap.hpp"
#include "solver/mccfr/cfr_data.h"
#include "solver/straregy_key/action_history_key.h"
#include "solver/straregy_key/action_key_registry.h"
#include "solver/straregy_key/cards_cluster_key.h"
#include "solver/straregy_key/strategy_key.h"

#include <cstddef>
#include <optional>
#include <utility>
#include <vector>
#include "solver/mccfr/hollow_mccfr_define.h"

using namespace std;

class HollowActionNode;

namespace hollow_mccfr {

struct UpdateRecord;

class BucketedCFRData {
    /*
    * This class is used to store the regret data 
    * Each distinct action corresponds to a separate bucket
    * Each bucket is a map from CardsClusterKey to RegretData
    * This way single entry corresponds to a single action and a single CardsClusterKey
    */

public:
    explicit BucketedCFRData(ActionKeyRegistry registry);

    static BucketedCFRData forTree(HollowActionNode& root);

    const ActionKeyRegistry& registry() const { return registry_; }
    vector<ActionBucket>& actionBuckets() { return action_buckets_; }
    const vector<ActionBucket>& actionBuckets() const { return action_buckets_; }

    optional<const RegretData*> findRegret(
        ActionId action_id, const CardsClusterKey& cards_key
    ) const;

    pair<RegretData&, bool> tryEmplaceRegret(
        ActionId action_id, const CardsClusterKey& cards_key, int n_actions
    );

    // Single-record CFR+ accumulation boundary used by parallel reduction.
    bool accumulateUpdateRecord(const UpdateRecord& record);

    size_t numInfosets() const;

    StrategyRegretMap<SKey> buildFlatRegretMap() const;
    void importFlatRegretMap(StrategyRegretMap<SKey>&& regret_data);

private:
    ActionKeyRegistry registry_;
    vector<ActionBucket> action_buckets_;
};

}  // namespace hollow_mccfr