#include "solver/infoset_data/cards_cluster.h"
#include "hand_data/stage.h"
#include <array>
#include <cassert>
#include <stdexcept>
#include <vector>
#include <unordered_map>
#include <cstdint>



Stage ICardsCluster::getStageFromNumberOfCards(int n_cards) {
    switch (n_cards) {
    case 2:
        return Stage::PREFLOP;
    case 5:
        return Stage::FLOP;
    case 6:
        return Stage::TURN;
    case 7:
        return Stage::RIVER;
    default:
        throw invalid_argument("Invalid number of cards");
    }
}


int ICardsCluster::getCluster(
    const vector<uint8_t>& canonical_cards
) const {
    Stage stage = getStageFromNumberOfCards(canonical_cards.size());
    return getCluster(canonical_cards, stage);
}

vector<int> ICardsCluster::getObservedStagesClusters(
    const vector<uint8_t>& canonical_cards, Stage last_stage
) const {
    vector<int> clusters;
    for (Stage s = Stage::PREFLOP; s <= last_stage; s = Stage(s + 1)) {
        clusters.push_back(getCluster(canonical_cards, s));
    }
    return clusters;
}

vector<int> ICardsCluster::getObservedStagesClusters(
    const vector<uint8_t>& canonical_cards
) const {
    Stage last_stage = getStageFromNumberOfCards(canonical_cards.size());
    return getObservedStagesClusters(canonical_cards, last_stage);
}


CardsClusterMap::CardsClusterMap(
    const unordered_map<array<uint8_t, 5>, int>& flop_cluster_map,
    const unordered_map<array<uint8_t, 6>, int>& turn_cluster_map,
    const unordered_map<array<uint8_t, 7>, int>& river_cluster_map,
    int n_flop_clusters,
    int n_turn_clusters,
    int n_river_clusters
) :
    flop_cluster_map_(flop_cluster_map),
    turn_cluster_map_(turn_cluster_map),
    river_cluster_map_(river_cluster_map),
    n_preflop_clusters_(52 * 52),
    n_flop_clusters_(n_flop_clusters),
    n_turn_clusters_(n_turn_clusters),
    n_river_clusters_(n_river_clusters)
{
    if (n_flop_clusters_ == -1) {
        for (const auto& [cards, cluster] : flop_cluster_map_) {
            n_flop_clusters_ = max(n_flop_clusters_, cluster);
        }
    }
    
    if (n_turn_clusters_ == -1) {
        for (const auto& [cards, cluster] : turn_cluster_map_) {
            n_turn_clusters_ = max(n_turn_clusters_, cluster);
        }
    }
    
    if (n_river_clusters_ == -1) {
        for (const auto& [cards, cluster] : river_cluster_map_) {
            n_river_clusters_ = max(n_river_clusters_, cluster);
        }
    }
}

int CardsClusterMap::getNClusters(Stage stage) const {
    switch (stage) {
        case Stage::PREFLOP:
            return n_preflop_clusters_;
        case Stage::FLOP:
            return n_flop_clusters_;
        case Stage::TURN:
            return n_turn_clusters_;
        case Stage::RIVER:
            return n_river_clusters_;
        default:
            throw invalid_argument("Invalid stage");
    }
}

int CardsClusterMap::getCluster(const vector<uint8_t>& canonical_cards, Stage stage) const {
    switch (stage) {
        case Stage::PREFLOP:
            return getPreflopCluster(canonical_cards);
        case Stage::FLOP:
            return getFlopCluster(canonical_cards);
        case Stage::TURN:
            return getTurnCluster(canonical_cards);
        case Stage::RIVER:
            return getRiverCluster(canonical_cards);
        default:
            throw invalid_argument("Invalid stage");
    }
}

int CardsClusterMap::getPreflopCluster(const vector<uint8_t>& canonical_cards) const {
    // todo need to check this function
    assert(canonical_cards[0] < canonical_cards[1]);
    
    uint8_t rank1 = canonical_cards[0] / 4;
    uint8_t rank2 = canonical_cards[1] / 4;
    uint8_t suit1 = canonical_cards[0] % 4;
    uint8_t suit2 = canonical_cards[1] % 4;
    bool same_suit = suit1 == suit2;

    if (same_suit) {
        return rank2 * 13 + rank1;
    } else {
        return rank1 * 13 + rank2;
    }
}

int CardsClusterMap::getFlopCluster(const vector<uint8_t>& canonical_cards) const {
    array<uint8_t, 5> cards;
    for (size_t i = 0; i < 5; i++) {
        cards[i] = canonical_cards[i];
    }
    return flop_cluster_map_.at(cards);
}

int CardsClusterMap::getTurnCluster(const vector<uint8_t>& canonical_cards) const {
    array<uint8_t, 6> cards;
    for (size_t i = 0; i < 6; i++) {
        cards[i] = canonical_cards[i];
    }
    return turn_cluster_map_.at(cards);
}

int CardsClusterMap::getRiverCluster(const vector<uint8_t>& canonical_cards) const {
    array<uint8_t, 7> cards;
    for (size_t i = 0; i < 7; i++) {
        cards[i] = canonical_cards[i];
    }
    return river_cluster_map_.at(cards);
}
