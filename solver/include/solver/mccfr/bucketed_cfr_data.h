#pragma once

#include "solver/mccfr/action_bucket.h"
#include "solver/mccfr/cfr_data.h"
#include "solver/mccfr/hollow_mccfr_define.h"
#include "solver/mccfr/update_record.h"
#include "solver/straregy_key/action_key_registry.h"
#include "solver/straregy_key/cards_key_registry.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

using namespace std;

namespace hollow_mccfr {

class BucketedCFRData {
    /*
    * This class is used to store the regret data
    * Each distinct action history corresponds to a separate bucket, indexed by action key id
    * Each bucket is a dense array of slots indexed by cards key id
    * This way a single slot corresponds to a single action history and a single cards key
    *
    * The class holds only the storage and its layout. The registries that give
    * ids their meaning stay outside: the training loop works on ids alone, and
    * the export/import paths take the registries as parameters.
    */

public:
    // one zero-valued bucket per action key id:
    // n_action_options from the action registry,
    // n_cards_keys from the cards registry of the (stage, player) acting there
    BucketedCFRData(
        const ActionKeyRegistry& action_key_registry,
        const CardsKeyRegistry& cards_key_registry
    );

    // same bucket sizes, every slot zero, used for testing
    BucketedCFRData sameLayoutEmpty() const;

    vector<ActionBucket>& actionBuckets() { return action_buckets_; }
    const vector<ActionBucket>& actionBuckets() const { return action_buckets_; }

    // inline: called once per action node visit in traversal
    span<const double> findRegretValues(
        uint32_t action_key_id, uint32_t cards_key_id
    ) const {
        return action_buckets_[action_key_id].getRegretValues(cards_key_id);
    }

    // inlined for efficiency: called once per record in the merge
    void accumulateUpdateRecord(const UpdateRecord& record) {
        const StrategyDelta& update = record.update;
        action_buckets_[record.action_key_id].accumulateData(
            record.cards_key_id,
            update.regret_delta,
            update.cumulative_strategy_delta
        );
    }

    // total number of allocated slots across all buckets,
    // including slots never visited during training
    size_t numInfosets() const;
    // number of slots with at least one non-zero value
    size_t numNonZeroInfosets() const;

    // Only non-zero slots are exported: a zero slot carries no information
    // beyond the uniform strategy the solver assumes for it anyway
    StrategyRegretMap<SKey> buildFlatRegretMap(
        const ActionKeyRegistry& action_key_registry,
        const CardsKeyRegistry& cards_key_registry
    ) const;

    // Build a store from the registries and load a saved map into it.
    // Every key of the map is resolved against the registries and written
    // into its slot. A key the registries do not know has no slot and throws:
    // the loaded strategy must have been trained on a key set the current
    // ranges and cluster map enumerate.
    static BucketedCFRData importFlatRegretMap(
        StrategyRegretMap<SKey>&& regret_data,
        const ActionKeyRegistry& action_key_registry,
        const CardsKeyRegistry& cards_key_registry
    );

private:
    // no buckets, used by sameLayoutEmpty
    BucketedCFRData() = default;

    vector<ActionBucket> action_buckets_;
};

}  // namespace hollow_mccfr
