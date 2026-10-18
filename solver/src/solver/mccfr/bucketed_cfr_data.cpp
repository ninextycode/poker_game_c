#include "solver/mccfr/bucketed_cfr_data.h"
#include "solver/mccfr/parallel_mccfr.h"

#include <cstdint>
#include <stdexcept>
#include <string>

using namespace hollow_mccfr;

BucketedCFRData::BucketedCFRData(
    const ActionKeyRegistry& action_key_registry,
    const CardsKeyRegistry& cards_key_registry
) {
    action_buckets_.reserve(action_key_registry.size());
    for (uint32_t action_key_id = 0; action_key_id < action_key_registry.size(); ++action_key_id) {
        Stage stage = action_key_registry.getCurrentStage(action_key_id);
        int player = action_key_registry.getCurrentPlayer(action_key_id);
        action_buckets_.emplace_back(
            cards_key_registry.size(stage, player),
            action_key_registry.getNChildren(action_key_id)
        );
    }
}

BucketedCFRData BucketedCFRData::sameLayoutEmpty() const {
    BucketedCFRData empty;
    empty.action_buckets_.reserve(action_buckets_.size());
    for (const ActionBucket& bucket : action_buckets_) {
        empty.action_buckets_.emplace_back(
            bucket.numCardsKeys(), bucket.numActionOptions()
        );
    }
    return empty;
}

span<const double> BucketedCFRData::findRegretValues(
    uint32_t action_key_id, uint32_t cards_key_id
) const {
    return action_buckets_[action_key_id].getRegretValues(cards_key_id);
}

void BucketedCFRData::accumulateUpdateRecord(const UpdateRecord& record) {
    const StrategyDelta& update = record.update;

    ActionBucket& bucket = action_buckets_[record.action_key_id];
    bucket.accumulateData(
        record.cards_key_id,
        update.regret_delta,
        update.cumulative_strategy_delta
    );
}

size_t BucketedCFRData::numInfosets() const {
    size_t n = 0;
    for (const ActionBucket& bucket : action_buckets_) {
        n += bucket.numCardsKeys();
    }
    return n;
}

size_t BucketedCFRData::numNonZeroInfosets() const {
    size_t n = 0;
    for (const ActionBucket& bucket : action_buckets_) {
        for (uint32_t cards_key_id = 0; cards_key_id < bucket.numCardsKeys(); ++cards_key_id) {
            if (!bucket.isSlotZero(cards_key_id)) {
                ++n;
            }
        }
    }
    return n;
}

StrategyRegretMap<SKey> BucketedCFRData::buildFlatRegretMap(
    const ActionKeyRegistry& action_key_registry,
    const CardsKeyRegistry& cards_key_registry
) const {
    if (action_buckets_.size() != action_key_registry.size()) {
        throw invalid_argument(
            "BucketedCFRData::buildFlatRegretMap: action registry does not match the layout"
        );
    }

    StrategyRegretMap<SKey> regret_data;
    regret_data.reserve(numNonZeroInfosets());

    for (uint32_t action_key_id = 0; action_key_id < action_buckets_.size(); ++action_key_id) {
        const ActionHistoryKey& action_key = action_key_registry.getActionHistoryKey(action_key_id);
        Stage stage = action_key_registry.getCurrentStage(action_key_id);
        int player = action_key_registry.getCurrentPlayer(action_key_id);
        const ActionBucket& bucket = action_buckets_[action_key_id];

        for (uint32_t cards_key_id = 0; cards_key_id < bucket.numCardsKeys(); ++cards_key_id) {
            if (bucket.isSlotZero(cards_key_id)) {
                continue;
            }
            span<const double> regret_values = bucket.getRegretValues(cards_key_id);
            span<const double> cum_strat = bucket.getCumStratNotNormValues(cards_key_id);
            const CardsClusterKey& cards_key =
                cards_key_registry.getCardsClusterKey(stage, player, cards_key_id);

            regret_data.emplace(
                SKey(cards_key, action_key),
                RegretData(
                    vector<double>(regret_values.begin(), regret_values.end()),
                    vector<double>(cum_strat.begin(), cum_strat.end())
                )
            );
        }
    }

    return regret_data;
}

BucketedCFRData BucketedCFRData::importFlatRegretMap(
    StrategyRegretMap<SKey>&& regret_data,
    const ActionKeyRegistry& action_key_registry,
    const CardsKeyRegistry& cards_key_registry
) {
    // every (stage, player) that acts somewhere in the tree must have a populated
    // cards key registry, otherwise no key of the saved map can be resolved there
    for (uint32_t action_key_id = 0; action_key_id < action_key_registry.size(); ++action_key_id) {
        Stage stage = action_key_registry.getCurrentStage(action_key_id);
        int player = action_key_registry.getCurrentPlayer(action_key_id);
        if (cards_key_registry.size(stage, player) == 0) {
            throw invalid_argument(
                "BucketedCFRData::importFlatRegretMap: empty cards key registry for stage "
                + to_string(int(stage)) + ", player " + to_string(player)
            );
        }
    }

    BucketedCFRData cfr_data(action_key_registry, cards_key_registry);

    for (auto& [key, regret] : regret_data) {
        // both lookups throw on a key the current registries do not enumerate
        uint32_t action_key_id = action_key_registry.getActionKeyId(key.actionKey());
        Stage stage = action_key_registry.getCurrentStage(action_key_id);
        int player = action_key_registry.getCurrentPlayer(action_key_id);
        uint32_t cards_key_id = cards_key_registry.getCardsKeyId(stage, player, key.cardsKey());

        cfr_data.action_buckets_[action_key_id].setData(
            cards_key_id,
            regret.getRegretSum(),
            regret.getCumulativeStrategyNotNorm()
        );
    }

    return cfr_data;
}
