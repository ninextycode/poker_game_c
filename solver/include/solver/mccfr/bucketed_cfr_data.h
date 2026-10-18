#pragma once

#include "solver/mccfr/action_bucket.h"
#include "solver/mccfr/cfr_data.h"
#include "solver/round_cards/cards_data_interface.h"
#include "solver/round_cards/hand_range.h"
#include "solver/straregy_key/action_key_registry.h"
#include "solver/straregy_key/cards_cluster_key.h"

#include <cstddef>
#include <vector>
#include "solver/mccfr/hollow_mccfr_define.h"
#include "solver/straregy_key/cards_key_registry.h"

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
    explicit BucketedCFRData(
        ActionKeyRegistry&& action_key_registry,
        vector<optional<CardsKeyRegistryStages>>&& cards_registry
    );

    const ActionKeyRegistry& registry() const { return action_key_registry_; }
    vector<ActionBucket>& actionBuckets() { return action_buckets_; }
    const vector<ActionBucket>& actionBuckets() const { return action_buckets_; }

    // optional<const RegretData*> findRegret(
    //     uint32_t action_key_id, const CardsClusterKey& cards_key
    // ) const;
    span<const double> findRegretValues(
        uint32_t action_key_id, const CardsClusterKey& cards_key
    ) const;

    // pair<RegretData&, bool> tryEmplaceRegret(
    //     uint32_t action_key_id, const CardsClusterKey& cards_key, int n_actions
    // );

    void accumulateUpdateRecord(const UpdateRecord& record);

    size_t numInfosets() const;

    StrategyRegretMap<SKey> buildFlatRegretMap() const;
    void importFlatRegretMap(StrategyRegretMap<SKey>&& regret_data);

private:
    // TODO ActionKeyRegistry is needed 
    // for allocation of action buckets and to generate buildFlatRegretMap
    // action_key_id already lives as a field of the hollow node 
    // alternative approach - keep registries outside, pass them to buildFlatRegretMap and to constructor
    // dont move them into the class
    // cards key id can be preallocated inside the mccfr loop
    ActionKeyRegistry action_key_registry_; 
    CardsKeyRegistry cards_key_registry_;
    vector<ActionBucket> action_buckets_;
};

}  // namespace hollow_mccfr