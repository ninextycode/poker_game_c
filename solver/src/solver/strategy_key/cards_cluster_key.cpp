#include "solver/straregy_key/cards_cluster_key.h"
#include "solver/straregy_key/hash_utils.h"
#include "solver/serialization/binary_utils.h"
#include <algorithm>
#include <stdexcept>


CardsClusterKey::CardsClusterKey(span<const uint32_t> clusters_on_observed_stages) {
    if (clusters_on_observed_stages.empty() || clusters_on_observed_stages.size() > N_BETTING_STAGES) {
        throw invalid_argument("CardsClusterKey: invalid cluster count");
    }

    n_clusters_ = uint8_t(clusters_on_observed_stages.size());
    copy(
        clusters_on_observed_stages.begin(),
        clusters_on_observed_stages.end(),
        clusters_.begin()
    );
}

vector<byte> CardsClusterKey::serialize() const {
    vector<byte> out;
    BinaryUtils::appendSpan(out, getClustersOnObservedStages());
    return out;
}

CardsClusterKey CardsClusterKey::deserialize(const vector<byte>& bytes) {
    size_t idx = 0;
    vector<uint32_t> clusters = BinaryUtils::readVec<uint32_t>(bytes, idx);
    if (idx != bytes.size()) {
        throw invalid_argument("CardsClusterKey::deserialize: trailing bytes");
    }
    return CardsClusterKey(clusters);
}

size_t CardsClusterKey::getHash() const {
    size_t hash = 0;
    hash = HashUtils::hashCombineWithSpan<uint32_t>(hash, getClustersOnObservedStages());
    return hash;
}

bool CardsClusterKey::operator==(const CardsClusterKey& other) const {
    if (n_clusters_ != other.n_clusters_) {
        return false;
    }
    return std::equal(
        clusters_.begin(),
        clusters_.begin() + n_clusters_,
        other.clusters_.begin()
    );
}
