#pragma once

#include "solver/infoset_data/cards_cluster.h"
#include "solver/infoset_data/cards_key.h"

using namespace std;


class ClusterCardsKey {
public:
    static void setCardsClusterMap(shared_ptr<CardsClusterMap> cards_cluster_map);

    ClusterCardsKey(const vector<uint8_t>& canonical_cards);
    size_t getHash() const;
    bool operator==(const ClusterCardsKey& other) const;

private:
    vector<int> clusters_on_observed_stages_;
    static shared_ptr<CardsClusterMap> cards_cluster_map_;
};

static_assert(CardsKey<ClusterCardsKey>, "ClusterCardsKey must be a CardsKey");