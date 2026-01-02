#pragma once

#include "game_model/round_view/RoundData.h"
#include <array>
#include <vector>


class CardsView {
public:
    explicit CardsView(RoundData& round_data);

    RoundData& data();
    const RoundData& data() const;

    void setFlop(int card1, int card2, int card3);
    void setTurn(int card);
    void setRiver(int card);

    void dealPlayerHands(const std::vector<Hand>& hands);
    void dealPlayerHand(int player_idx, const Hand& hand);

    std::array<int, 3> getFlop() const;
    int getTurn() const;
    int getRiver() const;

    bool allHandsDealt() const;

    const std::vector<int>& getCommunityCards() const;
    const std::vector<Hand>& getHands() const;
    std::vector<int> getHandRanks();
    std::vector<double> getEquity(const std::vector<int>& pot_players) const;

private:
    RoundData& round_data_;
};
