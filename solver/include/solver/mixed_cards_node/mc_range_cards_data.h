#pragma once

#include "hand_data/card.h"
#include "hand_data/hand.h"
#include "hand_data/stage.h"
#include "solver/mixed_cards_node/mc_live_cards_helper.h"
#include "solver/round_cards/player_round_cards.h"
#include "solver/shared_data/player_equity_store.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

using namespace std;


namespace mixed_cards {

/*
Class to store cards data for the case where we fix a single sampled hand
and other players have hand ranges
*/


class RangeCardsData {
public:
    using PlayerEquityMap = unordered_map<vector<Hand>, float, HandVectorHash>;
    using PlayerCanonicalMap = unordered_map<Hand, PlayerStageCanonicalCards, HandHash>;
    using RangeMask = array<bool, 1326>;

    explicit RangeCardsData(
        vector<RangeMask> range_masks,
        array<uint8_t, 3> flop
    );

    void setSampledHand(Hand hand);

    const Hand& getSampledHand() const;
    
    const vector<uint8_t>& getFlop() const;
    
    int getNumberOfTurns() const;
    int getNumberOfRivers() const;

    uint8_t getTurn(uint8_t turn_live_index) const;
    uint8_t getRiver(uint8_t turn_live_index, uint8_t river_live_index) const;

    double getSampledHandPlayerEquity(
        vector<Hand> opponent_hands,
        uint8_t turn_live_index = Card::NOT_SET,
        uint8_t river_live_index = Card::NOT_SET
    );

    const vector<uint8_t>& getSampledCanonicalHand() const;
    uint64_t getSampledCanonicalHandId() const;

    const vector<uint8_t>& getCanonicalHand(const Hand& hand) const;
    uint64_t getCanonicalHandId(const Hand& hand) const;

    const vector<uint8_t>& getSampledStageIndepCanonicalCards(
        uint8_t turn_live_index = Card::NOT_SET,
        uint8_t river_live_index = Card::NOT_SET
    ) const;

    const vector<uint8_t>& getSampledStageDepCanonicalCards(
        uint8_t turn_live_index = Card::NOT_SET,
        uint8_t river_live_index = Card::NOT_SET
    ) const;

    uint64_t getSampledStateIndepId(
        uint8_t turn_live_index = Card::NOT_SET,
        uint8_t river_live_index = Card::NOT_SET
    ) const;

    uint64_t getSampledStateDepId(
        uint8_t turn_live_index = Card::NOT_SET,
        uint8_t river_live_index = Card::NOT_SET
    ) const;

    const vector<uint8_t>& getStageIndepCanonicalCards(
        const Hand& hand,
        uint8_t turn_live_index = Card::NOT_SET,
        uint8_t river_live_index = Card::NOT_SET
    ) const;

    const vector<uint8_t>& getStageDepCanonicalCards(
        const Hand& hand,
        uint8_t turn_live_index = Card::NOT_SET,
        uint8_t river_live_index = Card::NOT_SET
    ) const;

    uint64_t getStateIndepId(
        const Hand& hand,
        uint8_t turn_live_index = Card::NOT_SET,
        uint8_t river_live_index = Card::NOT_SET
    ) const;

    uint64_t getStateDepId(
        const Hand& hand,
        uint8_t turn_live_index = Card::NOT_SET,
        uint8_t river_live_index = Card::NOT_SET
    ) const;


private:
    const PlayerStageCanonicalCards& getCanonicalCardsData(
        const Hand& hand,
        uint8_t turn_live_index,
        uint8_t river_live_index
    ) const;

    void initPlayerEquityStores();
    void initRoundCardsStores();

    Hand sampled_hand_;
    vector<RangeMask> range_masks_;

    LiveCardsHelper live_cards_;

    PlayerEquityMap sampled_player_flop_equity_store_;
    vector<PlayerEquityMap> sampled_player_turn_equity_stores_;
    vector<PlayerEquityMap> sampled_player_river_equity_stores_;

    PlayerCanonicalMap preflop_canonical_cards_;
    PlayerCanonicalMap flop_canonical_cards_;
    vector<PlayerCanonicalMap> turn_canonical_cards_;
    vector<PlayerCanonicalMap> river_canonical_cards_;
};

}  // namespace mixed_cards
