#include "solver/infoset_data/cluster_cards_key.h"
#include "solver/infoset_data/cards_cluster_map.h"
#include "solver/infoset_data/hash_utils.h"
#include "solver/binary_utils/binary_utils.h"
#include "round_view/canonical_form_cards.h"
#include "hand_data/hand.h"

#include <algorithm>
#include <stdexcept>

ClusterCardsKey ClusterCardsKey::fromStateDependentCanonical(
    const vector<uint8_t>& state_dependent_canonical,
    const CardsClusterMap& mapper
) {
    const size_t n = state_dependent_canonical.size();
    if (n != 2 && n != 5 && n != 6 && n != 7) {
        throw invalid_argument(
            "ClusterCardsKey::fromStateDependentCanonical: expected 2, 5, 6, or 7 cards"
        );
    }

    vector<uint32_t> clusters;
    clusters.reserve(4);

    // Preflop: first two cards are hole cards in stage-independent canonical form; sort for mapper.
    Hand hand{state_dependent_canonical[0], state_dependent_canonical[1]};
    if (hand[0] > hand[1]) {
        swap(hand[0], hand[1]);
    }
    clusters.push_back(mapper.getPreflopCluster(hand));

    // Flop: first five cards (hole + three board) are already stage-independent canonical.
    if (n >= 5) {
        vector<uint8_t> flop_si(
            state_dependent_canonical.begin(), state_dependent_canonical.begin() + 5
        );
        clusters.push_back(mapper.getFlopCluster(flop_si));
    }

    // Turn: first six cards are stage-dependent canonical; convert to SI, then cluster lookup.
    if (n >= 6) {
        vector<uint8_t> turn_sd(
            state_dependent_canonical.begin(), state_dependent_canonical.begin() + 6
        );
        vector<uint8_t> turn_si = CanonicalFormCards::cardsToCanonicalForm(
            turn_sd, CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT
        );
        clusters.push_back(mapper.getTurnCluster(turn_si));
    }

    // River: all seven cards are stage-dependent canonical; convert to SI, then cluster lookup.
    if (n >= 7) {
        vector<uint8_t> river_sd(
            state_dependent_canonical.begin(), state_dependent_canonical.begin() + 7
        );
        vector<uint8_t> river_si = CanonicalFormCards::cardsToCanonicalForm(
            river_sd, CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT
        );
        clusters.push_back(mapper.getRiverCluster(river_si));
    }

    return ClusterCardsKey(std::move(clusters));
}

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
