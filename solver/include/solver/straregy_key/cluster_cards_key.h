#pragma once

#include "solver/straregy_key/cards_key.h"

#include <cstddef>
#include <cstdint>
#include <vector>

using namespace std;

class CardsClusterMap;

class ClusterCardsKey {
public:
    ClusterCardsKey(vector<uint32_t> clusters_on_observed_stages);

    size_t getHash() const;
    bool operator==(const ClusterCardsKey& other) const;

    /** Cluster id per observed street (length 1–4: preflop … river). */
    const vector<uint32_t>& getClustersOnObservedStages() const { 
        return clusters_on_observed_stages_; 
    }

    vector<byte> serialize() const;
    static ClusterCardsKey deserialize(const vector<byte>& bytes);

private:
    vector<uint32_t> clusters_on_observed_stages_;
};

static_assert(CardsKey<ClusterCardsKey>, "ClusterCardsKey must be a CardsKey");
