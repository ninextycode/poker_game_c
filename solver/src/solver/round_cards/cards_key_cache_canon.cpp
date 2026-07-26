#include "solver/round_cards/cards_key_cache_canon.h"
#include "hand_data/stage.h"

CardsClusterKeyFromCanonCache::CardsClusterKeyFromCanonCache(
    shared_ptr<const CardsClusterMap> cards_cluster_map,
    shared_ptr<const SinglePlayerCanonCache> single_player_canon_cache
) :
    cards_cluster_map_(std::move(cards_cluster_map)),
    single_player_canon_cache_(std::move(single_player_canon_cache))
{}

CardsClusterKey CardsClusterKeyFromCanonCache::getClusterCardsKey(
    const Hand& hand, span<const uint8_t> community_cards
) const {
    bool skip_preflop = true;
    SinglePlayerCanonCache::StageValues canonical_ids =
        single_player_canon_cache_->getCanonicalIdsObservedStages(
            hand, community_cards, skip_preflop
        );

    // hand is a special case
    // TODO check if dealing with it separately is actually faster

    array<uint32_t, N_BETTING_STAGES> clusters{};
    uint8_t n_clusters = 0;

    uint32_t preflop_cluster = cards_cluster_map_->getPreflopCluster(hand);
    clusters[n_clusters++] = preflop_cluster;

    Stage last_stage = stageFromNCommunityCards(community_cards.size());
    for (Stage s = Stage::FLOP; s <= last_stage; s = Stage(s + 1)) {
        size_t i = size_t(s) - 1;
        clusters[n_clusters++] = cards_cluster_map_->getClusterByKey(
            s, canonical_ids.stage_values[i]
        );
    }
    return CardsClusterKey(span<const uint32_t>(clusters.data(), n_clusters));
}
