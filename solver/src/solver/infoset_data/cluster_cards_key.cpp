#include "solver/infoset_data/cluster_cards_key.h"
#include "solver/infoset_data/hash_utils.h"


shared_ptr<CardsClusterMap> ClusterCardsKey::cards_cluster_map_ = nullptr;

void ClusterCardsKey::setCardsClusterMap(shared_ptr<CardsClusterMap> cards_cluster_map) {
    cards_cluster_map_ = cards_cluster_map;
}

ClusterCardsKey::ClusterCardsKey(const vector<uint8_t>& canonical_cards) {
    clusters_on_observed_stages_ = \
        cards_cluster_map_->getObservedStagesClusters(
            canonical_cards
        );
}

size_t ClusterCardsKey::getHash() const {
    size_t hash = 0;
    hash = HashUtils::hashCombineWithVector<int>(hash, clusters_on_observed_stages_);
    return hash;
}

bool ClusterCardsKey::operator==(const ClusterCardsKey& other) const {
    return clusters_on_observed_stages_ == other.clusters_on_observed_stages_;
}