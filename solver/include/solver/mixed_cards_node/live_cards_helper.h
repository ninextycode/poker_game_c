#pragma once

#include "hand_data/card.h"
#include "hand_data/hand.h"
#include "hand_data/stage.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

using namespace std;


namespace mixed_cards {

class LiveCardsHelper {
public:
    explicit LiveCardsHelper(
        array<uint8_t, 3> flop
    );

    void setHands(vector<Hand> hands);

    const vector<uint8_t>& getFlop() const;
    const array<bool, 52>& getDeadCardsMask() const;

    int getNumberOfLiveCards(Stage stage) const;
    int getNumberOfTurns() const;
    int getNumberOfRivers() const;

    Stage getStage(
        uint8_t turn_live_index = Card::NOT_SET,
        uint8_t river_live_index = Card::NOT_SET
    ) const;

    uint8_t getCardByLiveIndex(
        uint8_t turn_live_index,
        uint8_t river_live_index = Card::NOT_SET
    ) const;
    uint8_t getTurn(uint8_t turn_live_index) const;
    uint8_t getRiver(uint8_t turn_live_index, uint8_t river_live_index) const;

    size_t getRiverDataStoreIndex(
        uint8_t turn_live_index,
        uint8_t river_live_index
    ) const;

    vector<uint8_t> getCommunityCards(
        uint8_t turn_live_index = Card::NOT_SET,
        uint8_t river_live_index = Card::NOT_SET
    ) const;

private:
    void assertNoDuplicateCards() const;
    void labelHandCardsDead(const Hand& hand, bool is_dead);
    void initTurnRiverLiveCards();

    vector<Hand> hands_;
    vector<uint8_t> frozen_flop_cards_;
    array<bool, 52> postflop_dead_cards_{};

    vector<uint8_t> turn_live_cards_;
    vector<vector<uint8_t>> river_live_cards_by_turn_live_index_;
};

}  // namespace mixed_cards
