#pragma once

#include "solver/round_cards/canonical_cards_cache.h"
#include "solver/round_cards/cards_data_interface.h"
#include "solver/straregy_key/cards_cluster_key.h"
#include "solver/straregy_key/cards_cluster_map.h"
#include <memory>
#include <span>

using namespace std;

class CardsClusterKeyFromCanonCache : public ICardsClusterKeyMap {
public:
    CardsClusterKeyFromCanonCache(
        shared_ptr<const CardsClusterMap> cards_cluster_map,
        shared_ptr<const SinglePlayerCanonCache> single_player_canon_cache
    );

    CardsClusterKey getClusterCardsKey(
        const Hand& hand,
        span<const uint8_t> community_cards
    ) const override;

    ~CardsClusterKeyFromCanonCache() = default;

private:
    shared_ptr<const CardsClusterMap> cards_cluster_map_;
    shared_ptr<const SinglePlayerCanonCache> single_player_canon_cache_;
};
