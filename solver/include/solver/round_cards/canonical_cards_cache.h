#pragma once

#include "solver/round_cards/cards_data_interface.h"
#include "gtl/phmap.hpp"
#include "hand_data/hand.h"
#include "hand_data/stage.h"
#include "solver/round_cards/hand_range.h"
#include "solver/straregy_key/cards_cluster_key.h"
#include "solver/straregy_key/cards_cluster_map.h"
#include <array>
#include <cstdint>
#include <span>
#include <vector>

using namespace std;

class SinglePlayerCanonCache {
public:
    using IdMap = gtl::flat_hash_map<uint64_t, uint64_t>;

    struct StageValues {
        array<uint64_t, N_BETTING_STAGES> stage_values{};
        uint8_t n_observed = 0;
    
        span<const uint64_t> observed() const;
        void add(uint64_t value);
    };

    SinglePlayerCanonCache() = default;
    ~SinglePlayerCanonCache() = default;

    uint64_t getCanonicalId(
        const Hand& hand,
        span<const uint8_t> community_cards
    ) const;

    StageValues getCanonicalIdsObservedStages(
        const Hand& hand,
        span<const uint8_t> community_cards,
        bool skip_preflop = false
    ) const;

    void precompute(
        const vector<HandRange>& player_ranges,
        span<const uint8_t> fixed_community_cards
    );

    static uint64_t getIntermediateKey(
        const Hand& hand,
        span<const uint8_t> community_cards
    );

    static StageValues getIntermKeysObservedStages(
        const Hand& hand,
        span<const uint8_t> community_cards,
        bool skip_preflop = true
    );

private:
    /** Indices into (a,b,c) sorted ascending by card value; used for order-invariant flop keys. */
    static array<uint8_t, 3> argsort3(uint8_t a, uint8_t b, uint8_t c);

    void insertCanonicalMapping(
        Stage stage,
        uint64_t interm_key,
        uint64_t canonical_id
    );

    const IdMap& getIdMap(Stage stage) const;
    IdMap& getIdMap(Stage stage);

    IdMap flop_id_to_canonical_id_map_;
    IdMap turn_id_to_canonical_id_map_;
    IdMap river_id_to_canonical_id_map_;
};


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
