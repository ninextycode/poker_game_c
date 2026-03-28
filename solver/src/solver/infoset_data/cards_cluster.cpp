#include "solver/infoset_data/cards_cluster.h"
#include "hand_data/stage.h"
#include <array>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <utility>
#include <vector>

namespace {

template <size_t N>
array<uint8_t, N> first_n_uint8(const vector<uint8_t>& v) {
    assert(v.size() >= N);
    array<uint8_t, N> out;
    memcpy(out.data(), v.data(), N);
    return out;
}

} // namespace

Stage CardsClusterMap::getStageFromNumberOfCards(int n_cards) {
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

int CardsClusterMap::getCluster(const vector<uint8_t>& canonical_cards) const {
    Stage stage = getStageFromNumberOfCards(static_cast<int>(canonical_cards.size()));
    return getCluster(canonical_cards, stage);
}


#include <iostream>

CardsClusterMap CardsClusterMap::readCardsClusterMap(const filesystem::path& folder) {
    cout << "loading flop clusters" << endl;
    auto flop_cluster_map = readStageCardsMapMP<5>(folder / "flop_clusters.bin");
    cout << "loaded flop clusters" << endl;
    cout << "loading turn clusters" << endl;
    auto turn_cluster_map = readStageCardsMapMP<6>(folder / "turn_clusters.bin");
    cout << "loaded turn clusters" << endl;
    cout << "loading river clusters" << endl;
    auto river_cluster_map = readStageCardsMapMP<7>(folder / "river_clusters.bin");
    cout << "loaded river clusters" << endl;

    return CardsClusterMap(
        std::move(flop_cluster_map),
        std::move(turn_cluster_map),
        std::move(river_cluster_map)
    );
}

CardsClusterMap::CardsClusterMap(
    CardsToIntMap<5> flop_cluster_map,
    CardsToIntMap<6> turn_cluster_map,
    CardsToIntMap<7> river_cluster_map,
    int n_flop_clusters,
    int n_turn_clusters,
    int n_river_clusters
) :
    flop_cluster_map_(std::move(flop_cluster_map)),
    turn_cluster_map_(std::move(turn_cluster_map)),
    river_cluster_map_(std::move(river_cluster_map)),
    n_preflop_clusters_(13 * 13),  // 13 ranks, 2 cards, suited and off-suit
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

int CardsClusterMap::getCluster(const vector<uint8_t>& sorted_canonical_cards, Stage stage) const {
    switch (stage) {
        case Stage::PREFLOP:
            return getPreflopCluster(sorted_canonical_cards);
        case Stage::FLOP:
            return getFlopCluster(sorted_canonical_cards);
        case Stage::TURN:
            return getTurnCluster(sorted_canonical_cards);
        case Stage::RIVER:
            return getRiverCluster(sorted_canonical_cards);
        default:
            throw invalid_argument("Invalid stage");
    }
}

int CardsClusterMap::getPreflopCluster(const Hand& hand) const {
    assert(hand[0] < hand[1]);

    uint8_t rank1 = hand[0] / 4;
    uint8_t rank2 = hand[1] / 4;
    uint8_t suit1 = hand[0] % 4;
    uint8_t suit2 = hand[1] % 4;
    bool same_suit = suit1 == suit2;

    if (same_suit) {
        return rank2 * 13 + rank1;
    } else {
        return rank1 * 13 + rank2;
    }
}

int CardsClusterMap::getFlopCluster(const array<uint8_t, 5>& cards) const {
    return flop_cluster_map_.at(cards);
}

int CardsClusterMap::getTurnCluster(const array<uint8_t, 6>& cards) const {
    return turn_cluster_map_.at(cards);
}

int CardsClusterMap::getRiverCluster(const array<uint8_t, 7>& cards) const {
    return river_cluster_map_.at(cards);
}

int CardsClusterMap::getPreflopCluster(const vector<uint8_t>& canonical_cards) const {
    return getPreflopCluster(first_n_uint8<2>(canonical_cards));
}

int CardsClusterMap::getFlopCluster(const vector<uint8_t>& sorted_canonical_cards) const {
    return getFlopCluster(first_n_uint8<5>(sorted_canonical_cards));
}

int CardsClusterMap::getTurnCluster(const vector<uint8_t>& sorted_canonical_cards) const {
    return getTurnCluster(first_n_uint8<6>(sorted_canonical_cards));
}

int CardsClusterMap::getRiverCluster(const vector<uint8_t>& sorted_canonical_cards) const {
    return getRiverCluster(first_n_uint8<7>(sorted_canonical_cards));
}
