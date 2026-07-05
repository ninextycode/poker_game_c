#include "solver/straregy_key/cluster_cards_key_factory.h"

#include <stdexcept>

ClusterCardsKeyFactory::ClusterCardsKeyFactory(shared_ptr<const CardsClusterMap> cards_cluster_mapper)
    : cards_cluster_mapper_(std::move(cards_cluster_mapper)) {}

CardsClusterKey ClusterCardsKeyFactory::createCardsKey(
    const RoundCards& round_cards,
    Stage stage,
    int player_idx
) const {
    if (!cards_cluster_mapper_) {
        throw invalid_argument("ClusterCardsKeyFactory: null cards cluster mapper");
    }

    const CardsClusterMap& m = *cards_cluster_mapper_;
    array<uint32_t, 4> clusters;
    uint8_t n_clusters = 0;

    for (Stage s = Stage::PREFLOP; s < Stage::SHOWDOWN; s = Stage(s + 1)) {
        if (stage >= s) {
            uint64_t cluster_map_key = round_cards.getClusterMapKey(s, player_idx);
            clusters[n_clusters++] = m.getClusterByKey(s, cluster_map_key);
        }
    }
    return CardsClusterKey(span<const uint32_t>(clusters.data(), n_clusters));
}
