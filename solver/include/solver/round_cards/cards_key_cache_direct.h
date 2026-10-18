#pragma once

#include "solver/round_cards/canonical_cards_cache.h"
#include "solver/round_cards/cards_data_interface.h"
#include "gtl/phmap.hpp"
#include "solver/straregy_key/cards_cluster_key.h"
#include "solver/straregy_key/cards_cluster_map.h"
#include <cstdint>
#include <span>

using namespace std;

class CardsClusterKeyDirectCache : public ICardsClusterKeyMap {
/*
    Direct means we skip canonical form and cache
    based on intermediate keys of SinglePlayerCanonCache
*/
public:
    using ClusterMap = gtl::flat_hash_map<uint64_t, uint32_t>;

    CardsClusterKeyDirectCache(
        const CardsClusterMap& cards_cluster_map,
        const SinglePlayerCanonCache& canonical_cache
    );

    CardsClusterKey getClusterCardsKey(
        const Hand& hand,
        span<const uint8_t> community_cards
    ) const override;

    const ClusterMap& getClusterMap(Stage stage) const;

private:
    ClusterMap& getMutableClusterMap(Stage stage);

    ClusterMap flop_cluster_map_;
    ClusterMap turn_cluster_map_;
    ClusterMap river_cluster_map_;
};
