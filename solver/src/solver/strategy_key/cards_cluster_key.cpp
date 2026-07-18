#include "solver/straregy_key/cards_cluster_key.h"
#include "solver/straregy_key/hash_utils.h"
#include "solver/serialization/binary_utils.h"
#include <algorithm>
#include <stdexcept>


CardsClusterKey::CardsClusterKey(span<const uint32_t> clusters_on_observed_stages) {
    if (clusters_on_observed_stages.empty() || clusters_on_observed_stages.size() > N_BETTING_STAGES) {
        throw invalid_argument("CardsClusterKey: invalid cluster count");
    }

    uint16_t n_clusters = uint16_t(clusters_on_observed_stages.size());
    key_bits |= n_clusters;

    if (n_clusters > 0) {
        key_bits |= (clusters_on_observed_stages[0] << 16);
    
        for (size_t i = 1; i < n_clusters; i++) {
            key_bits |= __uint128_t(clusters_on_observed_stages[i]) << 32 * i;
        }
    }
}

CardsClusterKey::CardsClusterKey(__uint128_t key_bits) : key_bits(key_bits) {
}

CardsClusterKey CardsClusterKey::getSubKey(Stage last_stage) const {
    if (last_stage > stage()) {
        throw invalid_argument("CardsClusterKey::getSubKey: last stage is greater than the last stage of the key");
    }
    if (last_stage == stage()) {
        return *this;
    }

    __uint128_t sub_key_bits = key_bits;
    // zero young stage bits with AND, then set last stage with OR
    sub_key_bits = (sub_key_bits & ~((1 << 16) - 1)) | last_stage;

    // zero old clusters bits over the last stage with AND
    sub_key_bits = sub_key_bits & ((1 << 32 * (last_stage + 1)) - 1);

    return CardsClusterKey(sub_key_bits);
}

vector<byte> CardsClusterKey::serialize() const {
    vector<byte> out;
    BinaryUtils::append<__uint128_t>(out, key_bits);
    return out;
}

CardsClusterKey CardsClusterKey::deserialize(const vector<byte>& bytes) {
    size_t idx = 0;
    __uint128_t key_bits = BinaryUtils::read<__uint128_t>(bytes, idx);
    return CardsClusterKey(key_bits);
}

size_t CardsClusterKey::getHash() const {
    size_t hash = 0;
    hash = HashUtils::hashCombineWithValue<__uint128_t>(hash, key_bits);
    return hash;
}

bool CardsClusterKey::operator==(const CardsClusterKey& other) const {
    return key_bits == other.key_bits;
}
