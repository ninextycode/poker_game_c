#pragma once

#include "round_view/abstract_round_data_view.h"
#include <array>
#include <cstdint>
#include <vector>


using namespace std;

class CardsView : public AbstractRoundDataView {
public:
    explicit CardsView(RoundData& round_data);

    void setFlop(uint8_t card1, uint8_t card2, uint8_t card3);
    void setTurn(uint8_t card);
    void setRiver(uint8_t card);

    void dealPlayerHands(const vector<Hand>& hands);
    void dealPlayerHand(int player_idx, const Hand& hand);

    array<uint8_t, 3> getFlop() const;
    uint8_t getTurn() const;
    uint8_t getRiver() const;

    bool allHandsDealt() const;

    const vector<uint8_t>& getCommunityCards() const;
    const vector<Hand>& getHands() const;
    vector<int> getHandRanks();
    vector<double> getEquity(const vector<int>& pot_players) const;
};
