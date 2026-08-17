#include "solver/mccfr/bucketed_cfr_data.h"
#include "solver/hollow_node/hollow_round_node.h"
#include "solver/mccfr/parallel_mccfr.h"

#include <stdexcept>

using namespace hollow_mccfr;

BucketedCFRData::BucketedCFRData(ActionKeyRegistry registry)
    : registry_(std::move(registry)),
      action_buckets_(registry_.size())
{}

BucketedCFRData BucketedCFRData::forTree(HollowActionNode& root) {
    return BucketedCFRData(ActionKeyRegistry::traverseTreeAssignIds(root));
}

optional<const RegretData*> BucketedCFRData::findRegret(
    ActionKeyId action_key_id, const CardsClusterKey& cards_key
) const {
    if (action_key_id >= action_buckets_.size()) {
        return nullopt;
    }

    const ActionBucketFlatMap& bucket = action_buckets_[action_key_id];
    auto it = bucket.find(cards_key);
    if (it == bucket.end()) {
        return nullopt;
    }
    return &it->second;
}

pair<RegretData&, bool> BucketedCFRData::tryEmplaceRegret(
    ActionKeyId action_key_id, const CardsClusterKey& cards_key, int n_actions
) {
    if (action_key_id >= action_buckets_.size()) {
        throw out_of_range("BucketedCFRData::tryEmplaceRegret: invalid action id");
    }

    ActionBucketFlatMap& bucket = action_buckets_[action_key_id];
    auto [it, inserted] = bucket.try_emplace(cards_key, n_actions);
    return {it->second, inserted};
}

bool BucketedCFRData::accumulateUpdateRecord(const UpdateRecord& record) {
    const StrategyDelta& update = record.update;
    if (update.regret_delta.size() != update.cumulative_strategy_delta.size()) {
        throw invalid_argument(
            "UpdateRecord regret_delta and cumulative_strategy_delta "
            "must have the same size"
        );
    }
    int n_actions = int(update.regret_delta.size());
    auto [regret_data, inserted] = tryEmplaceRegret(
        record.action_key_id, record.cards_key, n_actions
    );
    regret_data.accumulateRegretDelta(update.regret_delta);
    regret_data.accumulateStrategyDelta(update.cumulative_strategy_delta);
    return inserted;
}

size_t BucketedCFRData::numInfosets() const {
    size_t n = 0;
    for (const ActionBucketFlatMap& bucket : action_buckets_) {
        n += bucket.size();
    }
    return n;
}

StrategyRegretMap<SKey> BucketedCFRData::buildFlatRegretMap() const {
    StrategyRegretMap<SKey> regret_data;
    regret_data.reserve(numInfosets());

    for (ActionKeyId action_key_id = 0; action_key_id < action_buckets_.size(); ++action_key_id) {
        const ActionHistoryKey& action_key = registry_.getActionHistoryKey(action_key_id);
        for (const auto& [cards_key, regret] : action_buckets_[action_key_id]) {
            regret_data.emplace(SKey(cards_key, action_key), regret);
        }
    }

    return regret_data;
}

void BucketedCFRData::importFlatRegretMap(StrategyRegretMap<SKey>&& regret_data) {
    for (auto& [key, regret] : regret_data) {
        ActionKeyId action_key_id = registry_.getActionKeyId(key.actionKey());
        auto [it, inserted] = action_buckets_[action_key_id].try_emplace(
            std::move(key.cardsKey()), std::move(regret)
        );
        if (!inserted) {
            throw invalid_argument(
                "BucketedCFRData::importFlatRegretMap: duplicate cards key in bucket"
            );
        }
    }
}
