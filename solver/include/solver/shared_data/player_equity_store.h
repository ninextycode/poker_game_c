#pragma once

#include "hand_data/hand.h"
#include "hand_data/stage.h"
#include "solver/round_cards/round_cards.h"
#include <unordered_map>
#include <cstdint>
#include <vector>

using namespace std;

class PlayerEquityStore {
public:
    PlayerEquityStore(const RoundCards& round_cards);
    PlayerEquityStore() = default;

    void updateCards(const RoundCards& round_cards);
    
    ~PlayerEquityStore() = default;

    const vector<double>& getEquity(Stage stage, vector<int> players) const;

private:
    using PlayerEquityMap = unordered_map<uint16_t, vector<double>>;
    unordered_map<Stage, PlayerEquityMap> stage_to_player_equity_;

    void recalculateEquityData();

    static vector<double> calculateEquity(
        Stage stage,
        const vector<int>& players,
        const vector<Hand>& hands,
        const array<uint8_t, 5>& community_cards
    );

    static vector<int> playerMaskToIndices(uint16_t player_mask);
    static uint16_t indicesToPlayerMask(const vector<int>& indices);
};