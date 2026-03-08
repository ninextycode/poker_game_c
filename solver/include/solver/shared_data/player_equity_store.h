#pragma once

#include "hand_data/hand.h"
#include "hand_data/stage.h"
#include "solver/round_cards.h"
#include <unordered_map>
#include <cstdint>
#include <vector>

using namespace std;

class PlayerEquityStore {
public:
    PlayerEquityStore(const RoundCards& round_cards);

    void updateCards(const RoundCards& round_cards);
    
    ~PlayerEquityStore() = default;

    const vector<double>& getEquity(Stage stage, vector<int> players) const;

private:
    vector<Hand> hands_;
    array<uint8_t, 5> community_cards_;
    using PlayerEquityMap = unordered_map<uint16_t, vector<double>>;
    unordered_map<Stage, PlayerEquityMap> stage_to_player_equity_;

    void recalculateEquityData();

    vector<double> calculateEquity(
        Stage stage,
        const vector<int>& players
    ) const;

    static vector<int> playerMaskToIndices(uint16_t player_mask);
    static uint16_t indicesToPlayerMask(const vector<int>& indices);
};