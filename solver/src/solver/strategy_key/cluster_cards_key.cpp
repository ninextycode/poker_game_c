#include "solver/straregy_key/cluster_cards_key.h"
#include "solver/straregy_key/hash_utils.h"
#include "solver/binary_utils/binary_utils.h"
#include <stdexcept>


ClusterCardsKey::ClusterCardsKey(vector<uint32_t> clusters_on_observed_stages)
    : clusters_on_observed_stages_(std::move(clusters_on_observed_stages))
{}

vector<byte> ClusterCardsKey::serialize() const {
    vector<byte> out;
    BinaryUtils::appendVec(out, clusters_on_observed_stages_);
    return out;
}

ClusterCardsKey ClusterCardsKey::deserialize(const vector<byte>& bytes) {
    size_t idx = 0;
    vector<uint32_t> clusters = BinaryUtils::readVec<uint32_t>(bytes, idx);
    if (idx != bytes.size()) {
        throw invalid_argument("ClusterCardsKey::deserialize: trailing bytes");
    }
    ClusterCardsKey key(std::move(clusters));
    return key;
}

size_t ClusterCardsKey::getHash() const {
    size_t hash = 0;
    hash = HashUtils::hashCombineWithVector<uint32_t>(hash, clusters_on_observed_stages_);
    return hash;
}

bool ClusterCardsKey::operator==(const ClusterCardsKey& other) const {
    return clusters_on_observed_stages_ == other.clusters_on_observed_stages_;
}
