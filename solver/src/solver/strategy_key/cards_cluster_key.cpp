#include "solver/straregy_key/cards_cluster_key.h"
#include "solver/straregy_key/hash_utils.h"
#include "solver/serialization/binary_utils.h"
#include <stdexcept>


CardsClusterKey::CardsClusterKey(vector<uint32_t> clusters_on_observed_stages)
    : clusters_on_observed_stages_(std::move(clusters_on_observed_stages))
{}

vector<byte> CardsClusterKey::serialize() const {
    vector<byte> out;
    BinaryUtils::appendVec(out, clusters_on_observed_stages_);
    return out;
}

CardsClusterKey CardsClusterKey::deserialize(const vector<byte>& bytes) {
    size_t idx = 0;
    vector<uint32_t> clusters = BinaryUtils::readVec<uint32_t>(bytes, idx);
    if (idx != bytes.size()) {
        throw invalid_argument("CardsClusterKey::deserialize: trailing bytes");
    }
    CardsClusterKey key(std::move(clusters));
    return key;
}

size_t CardsClusterKey::getHash() const {
    size_t hash = 0;
    hash = HashUtils::hashCombineWithVector<uint32_t>(hash, clusters_on_observed_stages_);
    return hash;
}

bool CardsClusterKey::operator==(const CardsClusterKey& other) const {
    return clusters_on_observed_stages_ == other.clusters_on_observed_stages_;
}
