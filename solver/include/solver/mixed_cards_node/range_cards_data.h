#pragma once

#include "hand_data/hand.h"
#include "solver/round_cards/cards_data_interface.h"
#include "solver/straregy_key/cards_cluster_map.h"
#include "solver/straregy_key/cards_cluster_key.h"

#include <gtl/phmap.hpp>

#include <cstdint>
#include <memory>
#include <mutex>
#include <span>
#include <vector>

using namespace std;


// TODO obsolete classes to be removed

namespace mixed_cards {

class CardsClusterKeyMap : public ICardsClusterKeyMap {
public:
    CardsClusterKeyMap(
        shared_ptr<const CardsClusterMap> cards_cluster_map
    );

    CardsClusterKey getClusterCardsKey(
        const Hand& hand,
        span<const uint8_t> community_cards
    ) const override;

private:
    /** `getCardsFormId` on observed hole+board → cached `getCardsFormId` after STAGE_DEPENDENT canon (not `cardsToKey`). */
    static uint64_t sdCanonIdFromCards(
        span<const uint8_t> cards,
        mutex& raw_to_sd_mu,
        gtl::flat_hash_map<uint64_t, uint64_t>& raw_id_to_sd_canon_id
    );

    uint64_t getFlopSdCanonId(const Hand& hand, span<const uint8_t> flop) const;
    uint64_t getTurnSdCanonId(const Hand& hand, span<const uint8_t> turn) const;
    uint64_t getRiverSdCanonId(const Hand& hand, span<const uint8_t> river) const;

    // returned by value on purpose: the caches below are flat maps, whose elements are
    // invalidated by any concurrent insert, so a reference would outlive its lock
    CardsClusterKey getFlopClusterCardsKey(uint64_t flop_sd_canon_id) const;
    CardsClusterKey getTurnClusterCardsKey(uint64_t turn_sd_canon_id) const;
    CardsClusterKey getRiverClusterCardsKey(uint64_t river_sd_canon_id) const;

    shared_ptr<const CardsClusterMap> cards_cluster_map_;

    // TODO too many mutables?
    
    mutable mutex flop_key_mu_;
    mutable mutex turn_key_mu_;
    mutable mutex river_key_mu_;

    mutable mutex flop_raw_to_sd_mu_;
    mutable mutex turn_raw_to_sd_mu_;
    mutable mutex river_raw_to_sd_mu_;

    mutable gtl::flat_hash_map<uint64_t, uint64_t> flop_raw_id_to_sd_canon_id_;
    mutable gtl::flat_hash_map<uint64_t, uint64_t> turn_raw_id_to_sd_canon_id_;
    mutable gtl::flat_hash_map<uint64_t, uint64_t> river_raw_id_to_sd_canon_id_;

    mutable gtl::flat_hash_map<uint64_t, CardsClusterKey> flop_sd_canon_id_to_cluster_key_;
    mutable gtl::flat_hash_map<uint64_t, CardsClusterKey> turn_sd_canon_id_to_cluster_key_;
    mutable gtl::flat_hash_map<uint64_t, CardsClusterKey> river_sd_canon_id_to_cluster_key_;
};


class TwoPlayerEquityMap : public IEquityMap {
public:
    TwoPlayerEquityMap() = default;

    double getEquity(
        span<const Hand> hands,
        span<const uint8_t> community_cards,
        size_t player_index
    ) const override;

    vector<double> getEquity(
        span<const Hand> hands,
        span<const uint8_t> community_cards
    ) const override;

    double getEquityFirstPlayer(
        const Hand& first_player,
        const Hand& second_player,
        span<const uint8_t> community_cards
    ) const override;
    
private:
    mutable mutex equity_map_mutex_;
    mutable gtl::flat_hash_map<uint64_t, float> state_indep_to_first_equity_;
};

}  // namespace mixed_cards
