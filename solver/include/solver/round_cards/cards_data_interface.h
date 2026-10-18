#pragma once

#include "hand_data/hand.h"
#include "hand_data/stage.h"
#include "solver/straregy_key/cards_cluster_key.h"
#include <memory>
#include <optional>
#include <span>
#include <vector>

using namespace std;

/**
    Interface for equity calculation and cards cluster key mapping.
    Used in CFR solver
*/

class IPlayerEquityLookup {
public:
    virtual ~IPlayerEquityLookup() = default;

    virtual double getEquity(
        int equity_player_seat,
        span<const int> player_seats
    ) const = 0;
};

class IEquityMap {
public:
    virtual ~IEquityMap() = default;

    virtual double getEquity(
        span<const Hand> hands,
        span<const uint8_t> community_cards,
        size_t player_index
    ) const = 0;

    virtual vector<double> getEquity(
        span<const Hand> hands,
        span<const uint8_t> community_cards
    ) const = 0;

    virtual double getEquityFirstPlayer(
        const Hand& first_player,
        const Hand& second_player,
        span<const uint8_t> community_cards
    ) const = 0;

    // Default returns a scalar lookup that owns copies of the deal data.
    // community_cards must be the exact fixed-stage board prefix.
    // The returned lookup holds a non-owning reference to *this; the map must
    // outlive the lookup.
    virtual unique_ptr<IPlayerEquityLookup> makePlayerEquityLookup(
        span<const Hand> hands_by_seat,
        span<const uint8_t> community_cards_for_stage
    ) const;
};


class ICardsClusterKeyMap {
public:
    struct KeysByStages {
        optional<CardsClusterKey> preflop_key;
        optional<CardsClusterKey> flop_key;
        optional<CardsClusterKey> turn_key;
        optional<CardsClusterKey> river_key;

        optional<CardsClusterKey>& at(Stage stage);
        const optional<CardsClusterKey>& at(Stage stage) const;
    
        void reset();
    };

    virtual ~ICardsClusterKeyMap() = default;

    virtual CardsClusterKey getClusterCardsKey(
        const Hand& hand,
        span<const uint8_t> community_cards
    ) const = 0;


    // this funciton has a default implementation
    // implementation is based on the CardsClusterKey structure
    virtual KeysByStages getClusterCardsKeys(
        const Hand& hand,
        span<const uint8_t> community_cards,
        Stage first_stage = Stage::PREFLOP,
        Stage last_stage = Stage::RIVER
    ) const;

};
