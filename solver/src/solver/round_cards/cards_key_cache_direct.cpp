#include "solver/round_cards/cards_key_cache_direct.h"
#include "hand_data/stage.h"
#include <stdexcept>


const CardsClusterKeyDirectCache::ClusterMap&
CardsClusterKeyDirectCache::getClusterMap(Stage stage) const {
    switch (stage) {
        case Stage::FLOP: return flop_cluster_map_;
        case Stage::TURN: return turn_cluster_map_;
        case Stage::RIVER: return river_cluster_map_;
        default:
            throw invalid_argument("CardsClusterKeyDirectCache: invalid stage");
    }
}

CardsClusterKeyDirectCache::ClusterMap&
CardsClusterKeyDirectCache::getMutableClusterMap(Stage stage) {
    switch (stage) {
        case Stage::FLOP: return flop_cluster_map_;
        case Stage::TURN: return turn_cluster_map_;
        case Stage::RIVER: return river_cluster_map_;
        default:
            throw invalid_argument("CardsClusterKeyDirectCache: invalid stage");
    }
}

CardsClusterKeyDirectCache::CardsClusterKeyDirectCache(
    const CardsClusterMap& cards_cluster_map,
    const SinglePlayerCanonCache& canonical_cache
) {
    // we pull the intermediate keys from canonical_cache object
    // instead of having cards -> intermediate key -> canonical form -> cluster id 
    // compated to CardsClusterKeyFromCanonCache class, we drop canonocal form stage and get
    // cards -> intermediate key -> cluster id

    for (Stage stage = Stage::FLOP; stage <= Stage::RIVER; stage = Stage(stage + 1)) {
        const SinglePlayerCanonCache::IdMap& source = canonical_cache.getIdMap(stage);
        ClusterMap& stage_cluster_map = getMutableClusterMap(stage);

        stage_cluster_map.reserve(source.size());

        for (const auto& [intermediate_key, canonical_id] : source) {
            uint32_t cluster_id = cards_cluster_map.getClusterByKey(stage, canonical_id);
            auto [existing_it, newly_inserted] = stage_cluster_map.try_emplace(intermediate_key, cluster_id);
            if (!newly_inserted && existing_it->second != cluster_id) {
                throw logic_error(
                    "CardsClusterKeyDirectCache: conflicting cluster mapping"
                );
            }
        }
    }
}

CardsClusterKey CardsClusterKeyDirectCache::getClusterCardsKey(
    const Hand& hand,
    span<const uint8_t> community_cards
) const {
    if (community_cards.size() > 5 || community_cards.empty()) {
        throw invalid_argument(
            "CardsClusterKeyDirectCache: invalid number of community cards"
        );
    }

    SinglePlayerCanonCache::StageValues intermediate_keys =
        SinglePlayerCanonCache::getIntermKeysObservedStages(
            hand, community_cards, true
        );

    array<uint32_t, N_BETTING_STAGES> clusters{};
    uint8_t n_clusters = 0;

    clusters[n_clusters++] = hand.to169Index();

    for (size_t i = 0; i < intermediate_keys.n_observed; ++i) {
        Stage stage = Stage(i + 1);
        clusters[n_clusters++] = getClusterMap(stage).at(
            intermediate_keys.stage_values[i]
        );
    }

    return CardsClusterKey(span<const uint32_t>(clusters.data(), n_clusters));
}
