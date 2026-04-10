#pragma once

#include "solver/infoset_data/cards_key.h"

#include <cstddef>
#include <cstdint>
#include <vector>

using namespace std;

class CardsClusterMap;

class ClusterCardsKey {
public:
    ClusterCardsKey(vector<uint32_t> clusters_on_observed_stages);

    /**
     * Build cluster ids from a stage-dependent canonical card vector (same encoding as
     * RoundCards::getStageDependentCanonical*): lengths 2 (preflop), 5 (flop), 6 (turn), 7 (river).
     * Hole cards and flop (first 5) are already stage-independent canonical; turn/river prefixes are
     * converted with CanonicalFormCards::cardsToCanonicalForm(..., STAGE_INDEPENDENT).
     */
    static ClusterCardsKey fromStateDependentCanonical(
        const vector<uint8_t>& state_dependent_canonical,
        const CardsClusterMap& mapper
    );

    size_t getHash() const;
    bool operator==(const ClusterCardsKey& other) const;

    /** Cluster id per observed street (length 1–4: preflop … river). */
    const vector<uint32_t>& getClustersOnObservedStages() const { return clusters_on_observed_stages_; }

    vector<byte> serialize() const;
    static ClusterCardsKey deserialize(const vector<byte>& bytes);

private:
    vector<uint32_t> clusters_on_observed_stages_;
};

static_assert(CardsKey<ClusterCardsKey>, "ClusterCardsKey must be a CardsKey");
