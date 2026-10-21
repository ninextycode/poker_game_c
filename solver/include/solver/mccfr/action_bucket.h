#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>
#include "gtl/phmap.hpp"
#include "solver/straregy_key/cards_cluster_key.h"

using namespace std;


class ActionBucket {
/*
    Dense storage for one action history key
    Flat storage, indexed by cards key id values
    Each slot holds n_action_options regrets and cumulative strategy values.
    The slot set is fixed at construction, ids are [0, n_cards_keys).
*/
public:
    ActionBucket(size_t n_cards_keys, size_t n_action_options);

    size_t numActionOptions() const { return n_action_options_; }
    size_t numCardsKeys() const { return n_cards_keys_; }

    // throw exception on an invalid cards key id
    span<const double> getRegretValues(uint32_t cards_key_id) const {
        auto [start, end] = slotRange(cards_key_id, "ActionBucket::getRegretValues");
        const double* rv_data = regret_values_.data();
        return span<const double>(rv_data + start, rv_data + end);
    }
    span<const double> getCumStratNotNormValues(uint32_t cards_key_id) const {
        auto [start, end] = slotRange(cards_key_id, "ActionBucket::getCumStratNotNormValues");
        const double* csnn_data = cum_strat_not_norm_.data();
        return span<const double>(csnn_data + start, csnn_data + end);
    }

    // inlined for efficiency: called once per update record in the merge
    void accumulateData(
        uint32_t cards_key_id,
        span<const double> regret_values_delta,
        span<const double> cum_strat_delta
    ) {
        #ifndef NDEBUG
        if (regret_values_delta.size() != n_action_options_ ||
            cum_strat_delta.size() != n_action_options_) {
            throw invalid_argument("ActionBucket::accumulateData: shape mismatch");
        }
        #endif

        auto [start, end] = slotRange(cards_key_id, "ActionBucket::accumulateData");

        size_t slab_idx = 0;
        for (size_t i = 0; i < n_action_options_; i++) {
            slab_idx = start + i;
            // CFR+ regret sums are floored at zero
            regret_values_[slab_idx] = max(0.0, regret_values_[slab_idx] + regret_values_delta[i]);
            cum_strat_not_norm_[slab_idx] += cum_strat_delta[i];
        }
    }
    
    // overwrite a slot, used when loading a saved strategy
    void setData(
        uint32_t cards_key_id,
        span<const double> regret_values,
        span<const double> cum_strat
    );

    // true when every value of the slot is zero: never visited,
    // or visited without any effect on the strategy
    bool isSlotZero(uint32_t cards_key_id) const;

private:
    // [start, end) of the slot in both slabs, throw on an invalid id
    // inlined on the traversal and reduction hot paths; the cold throw stays out of line
    pair<size_t, size_t> slotRange(uint32_t cards_key_id, const char* where) const {
        size_t start = size_t(cards_key_id) * n_action_options_;
        size_t end = start + n_action_options_;
        if (end > data_size_) [[unlikely]] { throwInvalidId(where); }
        return {start, end};
    }
    [[noreturn]] static void throwInvalidId(const char* where);

    size_t n_action_options_;
    size_t n_cards_keys_;
    size_t data_size_;

    // strategy data used in training
    vector<double> regret_values_;
    // strategy data updated but not read during training, used in evaluation only
    vector<double> cum_strat_not_norm_;
};


// older class
class ActionBucketInternalCCKeyReg {
public:
    using cards_key_idx_map_t = gtl::flat_hash_map<CardsClusterKey, size_t>;

    // Version of the payload written by serialize(). Bump it whenever the slot
    // layout changes, so that older payloads are rejected outright instead of
    // being reinterpreted under the new layout.
    static constexpr uint32_t serialization_version = 1;

    ActionBucketInternalCCKeyReg(size_t n_action_options);

    // empty span on miss, do not create a new slot
    span<const double> findRegretValues(const CardsClusterKey& cards_key) const;

    // create a new zero-valued slot if it does not exist
    // return true if a new slot was created
    bool accumulateData(
        const CardsClusterKey& cards_key,
        span<const double> regret_values_delta,
        span<const double> cum_strat_delta
    );

    struct CRegretIterator {
        const double* values_ptr;
        size_t n_action_options;

        CRegretIterator(
            const double* values_ptr, size_t n_action_options);

        span<const double> operator*() const;
        bool operator==(const CRegretIterator& other) const;
        CRegretIterator& operator++();
    };

    struct CKeyRegretStratIterator {
        cards_key_idx_map_t::const_iterator it;
        const double* regret_values_ptr;
        const double* cum_strat_ptr;
        size_t n_action_options;
        CKeyRegretStratIterator(
            cards_key_idx_map_t::const_iterator it,
            const double* regret_values_ptr,
            const double* cum_strat_ptr,
            size_t n_action_options);
        tuple<
            const CardsClusterKey&,
            span<const double>,
            span<const double>
        > operator*() const;
        bool operator==(const CKeyRegretStratIterator& other) const;
        CKeyRegretStratIterator& operator++();
    };

    struct CKeyRegretIterator {
        cards_key_idx_map_t::const_iterator it;
        const double* regret_values_ptr;
        size_t n_action_options;
        CKeyRegretIterator(
            cards_key_idx_map_t::const_iterator it,
            const double* regret_values_ptr,
            size_t n_action_options);
        tuple<const CardsClusterKey&, span<const double>> operator*() const;
        bool operator==(const CKeyRegretIterator& other) const;
        CKeyRegretIterator& operator++();
    };

    // kr/krs and r iterators have different traversal order,
    // r gores over the values directly, kr/krs goes over the keys and then takes the values
    CRegretIterator cbegin_r() const;
    CRegretIterator cend_r() const;
    CKeyRegretStratIterator cbegin_krs() const;
    CKeyRegretStratIterator cend_krs() const;
    CKeyRegretIterator cbegin_kr() const;
    CKeyRegretIterator cend_kr() const;

    // Cards keys are written in slab order, so a round trip preserves every
    // slot index and re-serializing a loaded bucket reproduces the same bytes.
    vector<byte> serialize() const;
    static ActionBucketInternalCCKeyReg deserialize(const vector<byte>& bytes);

    size_t size() const;

private:
    // strategy data used in training
    vector<double> regret_values_;
    // strategy data updated but not read during training, used in evaluation only

    vector<double> cum_strat_not_norm_;
    // todo check if the map from 128 bit id is faster
    cards_key_idx_map_t key_to_index_map_;
    size_t n_action_options_;
};