#pragma once

#include "hand_data/hand.h"
#include "hand_data/stage.h"
#include "solver/round_cards/equity_precompute.h"
#include "solver/round_cards/round_cards.h"
#include <cstdint>
#include <filesystem>
#include <optional>
#include <unordered_map>
#include <vector>

using namespace std;

class PlayerEquityStore {
public:
    PlayerEquityStore() = default;

    PlayerEquityStore(
        optional<filesystem::path> flop_equity_precompute_dir,
        optional<filesystem::path> turn_equity_precompute_dir = nullopt
    );

    void updateCards(const RoundCards& round_cards, bool log_equity_phases = false);

    void setFirstEquityStage(Stage s);

    ~PlayerEquityStore() = default;

    const vector<double>& getEquity(Stage stage, vector<int> players) const;

private:
    Stage first_equity_stage_ = Stage::PREFLOP;

    using PlayerEquityMap = unordered_map<uint16_t, vector<double>>;
    unordered_map<Stage, PlayerEquityMap> stage_to_player_equity_;

    optional<EquityPrecomputeF32> flop_equity_precompute_;
    optional<EquityPrecomputeF32> turn_equity_precompute_;

    vector<double> calculateEquity(
        Stage stage,
        const vector<Hand>& hands,
        const array<uint8_t, 5>& community_cards
    ) const;

    static vector<double> flopEquityFromPrecompute(
        const EquityPrecomputeF32& pre,
        const vector<Hand>& hands,
        const array<uint8_t, 5>& community_cards
    );

    static vector<double> turnEquityFromPrecompute(
        const EquityPrecomputeF32& pre,
        const vector<Hand>& hands,
        const array<uint8_t, 5>& community_cards
    );

    static vector<int> playerMaskToIndices(uint16_t player_mask);
    static uint16_t indicesToPlayerMask(const vector<int>& indices);
};
