#pragma once

#include "hand_data/hand.h"
#include "hand_data/stage.h"
#include "solver/straregy_key/cards_cluster_key.h"
#include <optional>
#include <span>
#include <vector>

using namespace std;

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
        span<const uint8_t> community_cards
    ) const = 0;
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

    virtual KeysByStages getClusterCardsKeys(
        const Hand& hand,
        span<const uint8_t> community_cards,
        Stage first_stage = Stage::PREFLOP,
        Stage last_stage = Stage::RIVER
    ) const;
};
