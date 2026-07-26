#pragma once

#include "solver/round_cards/cards_data_interface.h"
#include "gtl/phmap.hpp"
#include "hand_data/hand.h"
#include "hand_data/stage.h"
#include "solver/round_cards/equity_calc.h"
#include "solver/round_cards/hand_range.h"
#include <array>
#include <span>
#include <utility>
#include <vector>

using namespace std;

class FirstPlayerEquityCache : public IEquityMap {
public:
    FirstPlayerEquityCache() = default;
    ~FirstPlayerEquityCache() override = default;

    double getEquity(
        span<const Hand> hands,
        span<const uint8_t> community_cards,
        size_t player_index
    ) const override;

    vector<double> getEquity(
        span<const Hand> hands,
        span<const uint8_t> community_cards
    ) const override;

    double getEquityFirstPlayer(
        const Hand& first_player,
        const Hand& second_player,
        span<const uint8_t> community_cards
    ) const override;

    void precompute(
        const HandRange& first_player_range,
        const HandRange& second_player_range,
        span<const uint8_t> fixed_community_cards,
        Stage first_stage = Stage::PREFLOP,
        Stage last_stage = Stage::TURN
    );

private:
    using EquityMap = gtl::flat_hash_map<uint64_t, float>;

    struct BoardPrefix {
        array<uint8_t, 5> cards{};
        uint8_t n = 0;
    };

    struct IntermediateKey {
        uint64_t key;
        bool hands_swapped = false;
    };

    float getFirstPlayerEquity(
        const Hand& hand0, const Hand& hand1,
        span<const uint8_t> community_cards
    ) const;

    static IntermediateKey getIntermediateKey(
        Hand hand0, Hand hand1,
        span<const uint8_t> community_cards
    );
    static IntermediateKey getIntermediateKey(
        Hand hand0, Hand hand1,
        const array<uint8_t, 5>& community_cards,
        size_t n_community
    );

    // Compute the canonical-orientation (intermediate key, first-player equity) for a
    // matchup without touching any map; used to fill the work buffers in precompute.
    pair<uint64_t, float> computeEquityEntry(
        const Hand& hand0, const Hand& hand1,
        const array<uint8_t, 5>& community_cards,
        size_t n_community
    ) const;
    // Enumerate every joint deal over the given boards, compute equities in parallel,
    // then build the stage's equity map in a single serial pass.
    // in_both_ranges[i] marks hands present in both players' ranges; it is used to
    // skip the redundant swapped orientation of a matchup (see precomputeStageBoards).
    void precomputeStageBoards(
        Stage stage,
        span<const BoardPrefix> boards,
        const vector<vector<Hand>>& player_hands,
        const array<bool, 1326>& in_both_ranges
    );
    static void insertEquityValueInto(
        EquityMap& equity_map, Stage stage, uint64_t intermediate_key, float equity
    );

    const EquityMap& getEquityMap(Stage stage) const;
    EquityMap& getEquityMap(Stage stage);

    const EquityCalc& equity_calc_ = EquityCalc::instance();
    EquityMap preflop_equity_cache_;
    EquityMap flop_equity_cache_;
    EquityMap turn_equity_cache_;
};
