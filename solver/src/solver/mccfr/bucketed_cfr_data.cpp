#include "solver/mccfr/bucketed_cfr_data.h"
#include "solver/hollow_node/hollow_round_node.h"
#include "solver/mccfr/parallel_mccfr.h"
#include "solver/straregy_key/cards_key_registry.h"

#include <cstdint>
#include <stdexcept>

using namespace hollow_mccfr;

BucketedCFRData::BucketedCFRData(
    ActionKeyRegistry&& action_key_registry,
    vector<optional<CardsKeyRegistryStages>>&& cards_registry
) :
    action_key_registry_(std::move(action_key_registry)),
    cards_key_registries_(std::move(cards_registry))
{
    action_buckets_.reserve(action_key_registry_.size());
    for (size_t i = 0; i < action_key_registry_.size(); i++) {
        action_buckets_.emplace_back(action_key_registry_.getNChildren(i));
    }
}

/*
optional<const RegretData*> BucketedCFRData::findRegret(
    uint32_t action_key_id, const CardsClusterKey& cards_key
) const {
    if (action_key_id >= action_buckets_.size()) {
        return nullopt;
    }

    const ActionBucket& bucket = action_buckets_[action_key_id];
    auto it = bucket.find(cards_key);
    if (it == bucket.end()) {
        return nullopt;
    }
    return &it->second;
}
*/
span<const double> BucketedCFRData::findRegretValues(
    uint32_t action_key_id, const CardsClusterKey& cards_key
) const {
    return action_buckets_[action_key_id].findRegretValues(cards_key);
}

/*
pair<RegretData&, bool> BucketedCFRData::tryEmplaceRegret(
    uint32_t action_key_id, const CardsClusterKey& cards_key, int n_actions
) {
    if (action_key_id >= action_buckets_.size()) {
        throw out_of_range("BucketedCFRData::tryEmplaceRegret: invalid action id");
    }

    ActionBucket& bucket = action_buckets_[action_key_id];
    auto [it, inserted] = bucket.try_emplace(cards_key, n_actions);
    return {it->second, inserted};
}
*/

void BucketedCFRData::accumulateUpdateRecord(const UpdateRecord& record) {
    const StrategyDelta& update = record.update;

    ActionBucket& bucket = action_buckets_[record.action_key_id];
    
    Stage stage = action_key_registry_.getCurrentStage(record.action_key_id);
    int player = action_key_registry_.getCurrentPlayer(record.action_key_id);
    
    uint32_t cards_key_id = cards_key_registry_.getCardsKeyId(
        stage, player, record.cards_key
    );

    bucket.accumulateData(
        cards_key_id,
        update.regret_delta,
        update.cumulative_strategy_delta
    );
}

size_t BucketedCFRData::numInfosets() const {
    size_t n = 0;
    for (const ActionBucket& bucket : action_buckets_) {
        n += bucket.size();
    }
    return n;
}

StrategyRegretMap<SKey> BucketedCFRData::buildFlatRegretMap() const {
    StrategyRegretMap<SKey> regret_data;
    regret_data.reserve(numInfosets());

    for (uint32_t action_key_id = 0; action_key_id < action_buckets_.size(); ++action_key_id) {
        const ActionHistoryKey& action_key = registry_.getActionHistoryKey(action_key_id);
        const ActionBucket& bucket = action_buckets_[action_key_id];
        for (auto it = bucket.cbegin_krs(); it != bucket.cend_krs(); ++it) {
            auto&& [cards_key, regret_values, cum_strat] = *it;

            vector<double> regret_values_vec(regret_values.begin(), regret_values.end());
            vector<double> cum_strat_vec(cum_strat.begin(), cum_strat.end());

            regret_data.emplace(
                SKey(cards_key, action_key),
                RegretData(regret_values_vec, cum_strat_vec)
            );
        }
    }

    return regret_data;
}

void BucketedCFRData::importFlatRegretMap(StrategyRegretMap<SKey>&& regret_data) {
    for (auto& [key, regret] : regret_data) {
        uint32_t action_key_id = registry_.getuint32_t(key.actionKey());
        ActionBucket& bucket = action_buckets_[action_key_id];

        bool inserted = bucket.accumulateData(
            std::move(key.cardsKey()),
            regret.getRegretSum(),
            regret.getCumulativeStrategyNotNorm()
        );

        if (!inserted) {
            throw invalid_argument(
                "BucketedCFRData::importFlatRegretMap: duplicate cards key in bucket"
            );
        }
    }
}
