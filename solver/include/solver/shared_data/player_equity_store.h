#pragma once

#include "hand_data/hand.h"
#include "hand_data/stage.h"
#include "solver/round_cards/round_cards.h"
#include <cstdint>
#include <optional>
#include <unordered_map>
#include <vector>

using namespace std;

class EquityCalc;

class PlayerEquityStore {
public:
    PlayerEquityStore(
        Stage first_stage = Stage::PREFLOP,
        Stage last_stage = Stage::SHOWDOWN
    );

    void updateCards(const RoundCards& round_cards);
    
    void updateCards(
        const vector<Hand>& hands_by_player_index,
        const vector<uint8_t>& community_cards
    );

    void setFirstEquityStage(Stage s);
    void setLastEquityStage(Stage s);

    ~PlayerEquityStore() = default;

    const vector<double>& getEquity(Stage stage, vector<int> players) const;

private:
    Stage first_equity_stage_;
    Stage last_equity_stage_;

    using PlayerEquityMap = unordered_map<uint16_t, vector<double>>;
    unordered_map<Stage, PlayerEquityMap> stage_to_player_equity_;

    static inline bool log_equity_phases_ = false;

    static vector<int> playerMaskToIndices(uint16_t player_mask);
    static uint16_t indicesToPlayerMask(const vector<int>& indices);
};
