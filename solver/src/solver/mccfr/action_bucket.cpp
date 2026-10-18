#include "solver/mccfr/action_bucket.h"
#include "solver/serialization/binary_utils.h"

#include <cstdint>
#include <limits>
#include <stdexcept>

namespace {

// Both CardsClusterKey representations serialize as one packed __uint128_t.
constexpr uint32_t kSerializedKeyBytes = uint32_t(sizeof(__uint128_t));

}  // namespace

ActionBucket::ActionBucket(
    size_t n_cards_keys, size_t n_action_options
) :
    n_action_options_(n_action_options),
    n_cards_keys_(n_cards_keys),
    data_size_(n_action_options_ * n_cards_keys_),
    regret_values_(data_size_),
    cum_strat_not_norm_(data_size_)
{
}

pair<size_t, size_t> ActionBucket::slotRange(
    uint32_t cards_key_id, const char* where
) const {
    size_t start = size_t(cards_key_id) * n_action_options_;
    size_t end = start + n_action_options_;
    if (end > data_size_) { throw out_of_range(where); }
    return {start, end};
}

span<const double> ActionBucket::getRegretValues(uint32_t cards_key_id) const {
    auto [start, end] = slotRange(cards_key_id, "ActionBucket::getRegretValues");
    const double* rv_data = regret_values_.data();
    return span<const double>(rv_data + start, rv_data + end);
}


span<const double> ActionBucket::getCumStratNotNormValues(uint32_t cards_key_id) const {
    auto [start, end] = slotRange(cards_key_id, "ActionBucket::getCumStratNotNormValues");
    const double* csnn_data = cum_strat_not_norm_.data();
    return span<const double>(csnn_data + start, csnn_data + end);
}

void ActionBucket::accumulateData(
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

void ActionBucket::setData(
    uint32_t cards_key_id,
    span<const double> regret_values,
    span<const double> cum_strat
) {
    if (regret_values.size() != n_action_options_ ||
        cum_strat.size() != n_action_options_) {
        throw invalid_argument("ActionBucket::setData: shape mismatch");
    }

    auto [start, end] = slotRange(cards_key_id, "ActionBucket::setData");
    copy(regret_values.begin(), regret_values.end(), regret_values_.begin() + start);
    copy(cum_strat.begin(), cum_strat.end(), cum_strat_not_norm_.begin() + start);
}

bool ActionBucket::isSlotZero(uint32_t cards_key_id) const {
    auto [start, end] = slotRange(cards_key_id, "ActionBucket::isSlotZero");
    for (size_t i = start; i < end; i++) {
        if (regret_values_[i] != 0.0 || cum_strat_not_norm_[i] != 0.0) {
            return false;
        }
    }
    return true;
}


// old class

// ============================================================================
// ActionBucketInternalCCKeyReg::CValueIterator
// ============================================================================

ActionBucketInternalCCKeyReg::CRegretIterator::CRegretIterator(
    const double* values_ptr, size_t n_action_options
) : values_ptr(values_ptr), n_action_options(n_action_options) {}

span<const double> ActionBucketInternalCCKeyReg::CRegretIterator::operator*() const {
    return span<const double>(values_ptr, n_action_options);
}

bool ActionBucketInternalCCKeyReg::CRegretIterator::operator==(const CRegretIterator& other) const {
    return values_ptr == other.values_ptr;
}

ActionBucketInternalCCKeyReg::CRegretIterator& ActionBucketInternalCCKeyReg::CRegretIterator::operator++() {
    values_ptr += n_action_options;
    return *this;
}


// ============================================================================
// ActionBucketInternalCCKeyReg::CKeyRegretStratIterator
// ============================================================================

ActionBucketInternalCCKeyReg::CKeyRegretStratIterator::CKeyRegretStratIterator(
    cards_key_idx_map_t::const_iterator it,
    const double* regret_values_ptr,
    const double* cum_strat_ptr,
    size_t n_action_options
) : it(it),
    regret_values_ptr(regret_values_ptr),
    cum_strat_ptr(cum_strat_ptr),
    n_action_options(n_action_options) {}

tuple<const CardsClusterKey&, span<const double>, span<const double>>
ActionBucketInternalCCKeyReg::CKeyRegretStratIterator::operator*() const {
    return {
        it->first,
        span<const double>(regret_values_ptr + it->second, n_action_options),
        span<const double>(cum_strat_ptr + it->second, n_action_options)
    };
}

bool ActionBucketInternalCCKeyReg::CKeyRegretStratIterator::operator==(
    const CKeyRegretStratIterator& other
) const {
    return it == other.it;
}

ActionBucketInternalCCKeyReg::CKeyRegretStratIterator& ActionBucketInternalCCKeyReg::CKeyRegretStratIterator::operator++() {
    ++it;
    return *this;
}


// ============================================================================
// ActionBucketInternalCCKeyReg::CKeyRegretIterator
// ============================================================================

ActionBucketInternalCCKeyReg::CKeyRegretIterator::CKeyRegretIterator(
    cards_key_idx_map_t::const_iterator it,
    const double* regret_values_ptr,
    size_t n_action_options
) : it(it),
    regret_values_ptr(regret_values_ptr),
    n_action_options(n_action_options) {}

tuple<const CardsClusterKey&, span<const double>>
ActionBucketInternalCCKeyReg::CKeyRegretIterator::operator*() const {
    return {
        it->first,
        span<const double>(regret_values_ptr + it->second, n_action_options)
    };
}

bool ActionBucketInternalCCKeyReg::CKeyRegretIterator::operator==(const CKeyRegretIterator& other) const {
    return it == other.it;
}

ActionBucketInternalCCKeyReg::CKeyRegretIterator& ActionBucketInternalCCKeyReg::CKeyRegretIterator::operator++() {
    ++it;
    return *this;
}

ActionBucketInternalCCKeyReg::CRegretIterator ActionBucketInternalCCKeyReg::cbegin_r() const {
    return CRegretIterator(regret_values_.data(), n_action_options_);
}

ActionBucketInternalCCKeyReg::CRegretIterator ActionBucketInternalCCKeyReg::cend_r() const {
    return CRegretIterator(
        regret_values_.data() + regret_values_.size(), n_action_options_);
}

ActionBucketInternalCCKeyReg::CKeyRegretStratIterator ActionBucketInternalCCKeyReg::cbegin_krs() const {
    return CKeyRegretStratIterator(
        key_to_index_map_.cbegin(),
        regret_values_.data(),
        cum_strat_not_norm_.data(),
        n_action_options_);
}

ActionBucketInternalCCKeyReg::CKeyRegretStratIterator ActionBucketInternalCCKeyReg::cend_krs() const {
    return CKeyRegretStratIterator(
        key_to_index_map_.cend(),
        regret_values_.data(),
        cum_strat_not_norm_.data(),
        n_action_options_);
}

ActionBucketInternalCCKeyReg::CKeyRegretIterator ActionBucketInternalCCKeyReg::cbegin_kr() const {
    return CKeyRegretIterator(
        key_to_index_map_.cbegin(), regret_values_.data(), n_action_options_);
}

ActionBucketInternalCCKeyReg::CKeyRegretIterator ActionBucketInternalCCKeyReg::cend_kr() const {
    return CKeyRegretIterator(
        key_to_index_map_.cend(), regret_values_.data(), n_action_options_);
}


// ============================================================================
// ActionBucketInternalCCKeyReg
// ============================================================================

ActionBucketInternalCCKeyReg::ActionBucketInternalCCKeyReg(size_t n_action_options) : n_action_options_(n_action_options) {}

size_t ActionBucketInternalCCKeyReg::size() const {
    return key_to_index_map_.size();
}

span<const double> ActionBucketInternalCCKeyReg::findRegretValues(const CardsClusterKey& cards_key) const {
    auto it = key_to_index_map_.find(cards_key);
    if (it == key_to_index_map_.end()) {
        return span<const double>();
    }
    size_t data_start = it->second;
    size_t data_end = data_start + n_action_options_;
    span<const double> regret_values = span<const double>(
        regret_values_.data() + data_start, data_end - data_start);
    return regret_values;
}

bool ActionBucketInternalCCKeyReg::accumulateData(
    const CardsClusterKey& cards_key,
    span<const double> regret_values_delta,
    span<const double> cum_strat_delta
) {
    auto [it, inserted] = key_to_index_map_.try_emplace(cards_key, regret_values_.size());

    #ifndef NDEBUG
    if (cards_key.size() != n_observed_stages_ ||
        regret_values_delta.size() != n_action_options_ ||
        cum_strat_delta.size() != n_action_options_) {
        throw invalid_argument("ActionBucketInternalCCKeyReg::accumulateData: shape mismatch");
    }
    #endif
    
    if (inserted) {
        regret_values_.resize(regret_values_.size() + n_action_options_);
        cum_strat_not_norm_.resize(cum_strat_not_norm_.size() + n_action_options_);
    }

    size_t data_start = it->second;
    
    size_t slab_idx = 0;
    for (size_t i = 0; i < n_action_options_; i++) {
        slab_idx = data_start + i;
        regret_values_[slab_idx] = max(0.0, regret_values_[slab_idx] + regret_values_delta[i]);
        cum_strat_not_norm_[slab_idx] += cum_strat_delta[i];
    }

    return inserted;
}


// ============================================================================
// ActionBucketInternalCCKeyReg serialization
// ============================================================================

vector<byte> ActionBucketInternalCCKeyReg::serialize() const {
    const size_t n_slots = size();

    // Invert the map so keys can be written in slab order. 
    vector<const CardsClusterKey*> key_of_slot(n_slots, nullptr);
    for (const auto& [cards_key, value_offset] : key_to_index_map_) {
        const size_t slot = value_offset / n_action_options_;
        if (slot >= n_slots || key_of_slot[slot] != nullptr) {
            throw invalid_argument(
                "ActionBucketInternalCCKeyReg::serialize: out of range or duplicated slot index"
            );
        }
        key_of_slot[slot] = &cards_key;
    }

    vector<byte> out;
    BinaryUtils::append<uint32_t>(out, serialization_version);
    BinaryUtils::append<uint32_t>(out, kSerializedKeyBytes);
    BinaryUtils::append<uint64_t>(out, uint64_t(n_action_options_));
    BinaryUtils::append<uint64_t>(out, uint64_t(n_slots));

    for (const CardsClusterKey* cards_key : key_of_slot) {
        const vector<byte> key_payload = cards_key->serialize();
        if (key_payload.size() != kSerializedKeyBytes) {
            throw invalid_argument(
                "ActionBucketInternalCCKeyReg::serialize: unexpected cards key payload size"
            );
        }
        out.insert(out.end(), key_payload.begin(), key_payload.end());
    }

    BinaryUtils::appendVec(out, regret_values_);
    BinaryUtils::appendVec(out, cum_strat_not_norm_);

    return out;
}

ActionBucketInternalCCKeyReg ActionBucketInternalCCKeyReg::deserialize(const vector<byte>& bytes) {
    size_t idx = 0;

    const uint32_t version = BinaryUtils::read<uint32_t>(bytes, idx);
    if (version != serialization_version) {
        throw invalid_argument(
            "ActionBucketInternalCCKeyReg::deserialize: unsupported payload version"
        );
    }

    const uint32_t key_payload_bytes = BinaryUtils::read<uint32_t>(bytes, idx);
    if (key_payload_bytes != kSerializedKeyBytes) {
        throw invalid_argument(
            "ActionBucketInternalCCKeyReg::deserialize: unexpected cards key payload size"
        );
    }

    const uint64_t n_action_options = BinaryUtils::read<uint64_t>(bytes, idx);
    const uint64_t n_slots = BinaryUtils::read<uint64_t>(bytes, idx);

    ActionBucketInternalCCKeyReg bucket{n_action_options};
    bucket.key_to_index_map_.reserve(n_slots);

    vector<byte> key_payload(key_payload_bytes);
    for (uint64_t slot = 0; slot < n_slots; ++slot) {
        const byte* key_begin = &bytes[idx];
        const byte* key_end = key_begin + key_payload_bytes;
        key_payload.assign(key_begin, key_end);
        idx += key_payload_bytes;

        const bool inserted = bucket.key_to_index_map_.try_emplace(
            CardsClusterKey::deserialize(key_payload),
            size_t(slot) * size_t(n_action_options)
        ).second;
        if (!inserted) {
            throw invalid_argument(
                "ActionBucketInternalCCKeyReg::deserialize: duplicate cards key in bucket"
            );
        }
    }

    bucket.regret_values_ = BinaryUtils::readVec<double>(bytes, idx);
    bucket.cum_strat_not_norm_ = BinaryUtils::readVec<double>(bytes, idx);

    const size_t n_values = size_t(n_slots) * size_t(n_action_options);
    if (bucket.regret_values_.size() != n_values ||
        bucket.cum_strat_not_norm_.size() != n_values) {
        throw invalid_argument(
            "ActionBucketInternalCCKeyReg::deserialize: value slabs do not match the slot count"
        );
    }
    if (idx != bytes.size()) {
        throw invalid_argument("ActionBucketInternalCCKeyReg::deserialize: trailing bytes");
    }

    return bucket;
}