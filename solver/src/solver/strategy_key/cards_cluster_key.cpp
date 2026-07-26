#include "solver/straregy_key/cards_cluster_key.h"
#include "solver/serialization/binary_utils.h"
#include <stdexcept>


namespace {

__uint128_t prefixMaskForSize(size_t n_clusters) {
    if (n_clusters >= N_BETTING_STAGES) {
        return ~__uint128_t{0};
    }
    return (__uint128_t{1} << (32 * n_clusters)) - 1;
}

void throwOnInvalidKeyBits(__uint128_t bits) {
    size_t n = bits & 0xFFFF;
    if (n < 1 || n > N_BETTING_STAGES) {
        throw invalid_argument("CardsClusterKeyBytes: invalid size in key_bits");
    }
    if ((bits & ~prefixMaskForSize(n)) != 0) {
        throw invalid_argument(
            "CardsClusterKeyBytes: non-zero bits outside observed prefix in key_bits"
        );
    }
}

}  // namespace



CardsClusterKeyBytes::CardsClusterKeyBytes(span<const uint32_t> clusters_on_observed_stages) {
    if (clusters_on_observed_stages.empty() || clusters_on_observed_stages.size() > N_BETTING_STAGES) {
        throw invalid_argument("CardsClusterKeyBytes: invalid cluster count");
    }

    uint16_t n_clusters = uint16_t(clusters_on_observed_stages.size());
    key_bits |= n_clusters;
    key_bits |= (clusters_on_observed_stages[0] << 16);
    for (size_t i = 1; i < clusters_on_observed_stages.size(); i++) {
        key_bits |= __uint128_t(clusters_on_observed_stages[i]) << 32 * i;
    }
}

CardsClusterKeyBytes::CardsClusterKeyBytes(__uint128_t key_bits) : key_bits(key_bits) {
    throwOnInvalidKeyBits(key_bits);
}

uint32_t CardsClusterKeyBytes::getCluster(Stage stage) const {
    // expected size = (stage + 1) or longer
    if (size() < (size_t(stage) + 1)) {
        throw invalid_argument("CardsClusterKeyBytes::getCluster: stage not in key prefix");
    }

    switch (stage) {
        case Stage::PREFLOP:
            return getPreflopCluster();
        case Stage::FLOP:
            return getFlopCluster();
        case Stage::TURN:
            return getTurnCluster();
        case Stage::RIVER:
            return getRiverCluster();
        default:
            throw invalid_argument("CardsClusterKeyBytes::getCluster: invalid stage");
    }
}

CardsClusterKeyBytes CardsClusterKeyBytes::getSubKey(Stage last_stage) const {
    if (last_stage > stage()) {
        throw invalid_argument(
            "CardsClusterKeyBytes::getSubKey: last stage is greater than the last stage of the key"
        );
    }
    if (last_stage == stage()) {
        return *this;
    }

    size_t new_size = size_t(last_stage) + 1;
    __uint128_t sub_key_bits = key_bits;
    
    // zero size bits (16 low bits) with AND, then set last stage with OR
    sub_key_bits = (sub_key_bits & ~(__uint128_t{0xFFFF})) | new_size;
    // zero clusters bits (high bits) above the last stage with AND
    sub_key_bits &= prefixMaskForSize(new_size);

    return CardsClusterKeyBytes(sub_key_bits);
}

vector<byte> CardsClusterKeyBytes::serialize() const {
    vector<byte> out;
    BinaryUtils::append<__uint128_t>(out, key_bits);
    return out;
}

CardsClusterKeyBytes CardsClusterKeyBytes::deserialize(const vector<byte>& bytes) {
    if (bytes.size() != sizeof(__uint128_t)) {
        throw invalid_argument("CardsClusterKeyBytes::deserialize: invalid payload size");
    }
    size_t idx = 0;
    __uint128_t key_bits = BinaryUtils::read<__uint128_t>(bytes, idx);
    return CardsClusterKeyBytes(key_bits);
}


// ====================================================================================
// CardsClusterKeyArray implementation
// ====================================================================================

CardsClusterKeyArray::CardsClusterKeyArray(span<const uint32_t> clusters_on_observed_stages) {
    if (clusters_on_observed_stages.empty() || clusters_on_observed_stages.size() > max_observed_stages) {
        throw invalid_argument("CardsClusterKeyArray: invalid cluster count");
    }

    n_observed_stages_ = uint8_t(clusters_on_observed_stages.size());
    for (uint8_t i = 0; i < n_observed_stages_; ++i) {
        clusters_[i] = clusters_on_observed_stages[i];
    }
}

CardsClusterKeyArray::CardsClusterKeyArray(const CardsClusterKeyBytes& packed_key) {
    n_observed_stages_ = uint8_t(packed_key.size());
    for (uint8_t i = 0; i < n_observed_stages_; ++i) {
        clusters_[i] = packed_key.getCluster(Stage(i));
    }
}

uint32_t CardsClusterKeyArray::getCluster(Stage stage) const {
    if (size() < size_t(stage) + 1) {
        throw invalid_argument("CardsClusterKeyArray::getCluster: stage not in key prefix");
    }

    switch (stage) {
        case Stage::PREFLOP:
        case Stage::FLOP:
        case Stage::TURN:
        case Stage::RIVER:
            return clusters_[size_t(stage)];
        default:
            throw invalid_argument("CardsClusterKeyArray::getCluster: invalid stage");
    }
}

CardsClusterKeyArray CardsClusterKeyArray::getSubKey(Stage last_stage) const {
    if (last_stage > stage()) {
        throw invalid_argument(
            "CardsClusterKeyArray::getSubKey: last stage is greater than the last stage of the key"
        );
    }
    if (last_stage == stage()) {
        return *this;
    }

    CardsClusterKeyArray sub_key = *this;
    sub_key.n_observed_stages_ = uint8_t(size_t(last_stage) + 1);
    for (uint8_t i = sub_key.n_observed_stages_; i < max_observed_stages; ++i) {
        sub_key.clusters_[i] = 0;
    }
    return sub_key;
}

CardsClusterKeyBytes CardsClusterKeyArray::toPacked() const {
    return CardsClusterKeyBytes(getClustersOnObservedStages());
}

vector<byte> CardsClusterKeyArray::serialize() const {
    return toPacked().serialize();
}

CardsClusterKeyArray CardsClusterKeyArray::deserialize(const vector<byte>& bytes) {
    return CardsClusterKeyArray(CardsClusterKeyBytes::deserialize(bytes));
}
