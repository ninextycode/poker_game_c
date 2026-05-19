#pragma once

#include "hand_data/hand.h"
#include "solver/straregy_key/cards_cluster_map.h"
#include "solver/straregy_key/cards_cluster_key.h"

#include <gtl/phmap.hpp>

#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

using namespace std;


namespace mixed_cards {

class CardsClusterKeyMap {
public:
    CardsClusterKeyMap(
        shared_ptr<const CardsClusterMap> cards_cluster_map
    );

    const CardsClusterKey& getClusterCardsKey(
        const Hand& hand,
        const vector<uint8_t>& community_cards
    );

private:
    /** `getCardsFormId` on observed hole+board → cached `getCardsFormId` after STAGE_DEPENDENT canon (not `cardsToKey`). */
    static uint64_t sdCanonIdFromCards(
        vector<uint8_t> cards,
        mutex& raw_to_sd_mu,
        gtl::flat_hash_map<uint64_t, uint64_t>& raw_id_to_sd_canon_id
    );

    uint64_t getFlopSdCanonId(const Hand& hand, const vector<uint8_t>& flop);
    uint64_t getTurnSdCanonId(const Hand& hand, const vector<uint8_t>& turn);
    uint64_t getRiverSdCanonId(const Hand& hand, const vector<uint8_t>& river);

    const CardsClusterKey& getFlopClusterCardsKey(uint64_t flop_sd_canon_id);
    const CardsClusterKey& getTurnClusterCardsKey(uint64_t turn_sd_canon_id);
    const CardsClusterKey& getRiverClusterCardsKey(uint64_t river_sd_canon_id);

    shared_ptr<const CardsClusterMap> cards_cluster_map_;

    mutex flop_key_mu_;
    mutex turn_key_mu_;
    mutex river_key_mu_;

    mutex flop_raw_to_sd_mu_;
    mutex turn_raw_to_sd_mu_;
    mutex river_raw_to_sd_mu_;

    gtl::flat_hash_map<uint64_t, uint64_t> flop_raw_id_to_sd_canon_id_;
    gtl::flat_hash_map<uint64_t, uint64_t> turn_raw_id_to_sd_canon_id_;
    gtl::flat_hash_map<uint64_t, uint64_t> river_raw_id_to_sd_canon_id_;

    gtl::flat_hash_map<uint64_t, CardsClusterKey> flop_sd_canon_id_to_cluster_key_;
    gtl::flat_hash_map<uint64_t, CardsClusterKey> turn_sd_canon_id_to_cluster_key_;
    gtl::flat_hash_map<uint64_t, CardsClusterKey> river_sd_canon_id_to_cluster_key_;

};


class IEquityMap {
public:
    virtual ~IEquityMap() = default;

    virtual double calculateEquityFirstPlayer(
        const Hand& first_player,
        const vector<Hand>& opponents,
        const vector<uint8_t>& community_cards
    ) const = 0;

    virtual vector<double> calculateEquity(
        const vector<Hand>& hands,
        const vector<uint8_t>& community_cards
    ) const = 0;
};


class TwoPlayerEquityMap : public IEquityMap {
public:
    TwoPlayerEquityMap() = default;

    double calculateEquityFirstPlayer(
        const Hand& first_player,
        const vector<Hand>& opponents,
        const vector<uint8_t>& community_cards
    ) const override;

    vector<double> calculateEquity(
        const vector<Hand>& hands,
        const vector<uint8_t>& community_cards
    ) const override;
    
private:
    mutable mutex equity_map_mutex_;
    mutable gtl::flat_hash_map<uint64_t, double> state_indep_to_first_equity_;
};

}  // namespace mixed_cards
