#pragma once

#include "hand_data/hand.h"
#include "solver/round_cards/hand_range.h"
#include "solver/misc_utils/rng.h"
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

using namespace std;

/**
 * Random dealing: weighted ranges, uniform by player index, board runout.
 * RoundCards is storage + canonicals only.
 * Zero players is allowed: sampleRoundCards yields empty hands and a full board (respecting freezes).
 */

class CardSampler {
public:
    // nullopt range means dead players
    explicit CardSampler(vector<optional<HandRange>> player_ranges, uint64_t seed);

    // all ranges are uniform
    explicit CardSampler(int n_players, uint64_t seed);

    void seed(uint64_t s);

    void sampleCards(vector<Hand>& hands, vector<uint8_t>& community_cards);

    void sampleHands(vector<Hand>& hands);

    void freezeHand(int player_idx, const Hand& hand);
    void freezeFlop(const array<uint8_t, 3>& flop);
    void freezeTurn(uint8_t turn);
    void freezeRiver(uint8_t river);
    void unfreezeAll();

private:
    static void markDead(array<bool, 52>& dead, uint8_t card);
    void rebuildFrozenDead();

    void setFrozenHands(vector<Hand>& hands);
    void setHandsCounts();

    void sampleHands(
        array<bool, 52>& dead,
        vector<Hand>& hands
    );

    void sampleHandsUniform(
        array<bool, 52>& dead,
        vector<Hand>& hands
    );
    void sampleHandsOneRangeRestUniform(
        array<bool, 52>& dead,
        vector<Hand>& hands
    );
    void sampleHandsProductReject(
        array<bool, 52>& dead,
        vector<Hand>& hands
    );

    void sampleCommunity(array<bool, 52>& dead, vector<uint8_t>& community_cards);

    Hand sampleHand(const HandRange& range, const array<bool, 52>& dead);
    Hand sampleUniformHand(const array<bool, 52>& dead);
    uint8_t sampleRandomCard(const array<bool, 52>& dead);

    static bool handUsesDeadCard(const Hand& hand, const array<bool, 52>& dead);
    static bool areHandsDisjoint(const vector<Hand>& hands, const vector<bool>& check_hand_mask);

    rng::SplitMix64 rng_;
    vector<optional<HandRange>> player_ranges_;
    int n_players_;
    int n_frozen_players_;
    int n_ranged_players_;
    int n_uniform_players_;
    int first_ranged_player_;
    vector<optional<Hand>> frozen_hands_;
    optional<array<uint8_t, 3>> frozen_;
    optional<uint8_t> frozen_turn_;
    optional<uint8_t> frozen_river_;

    // Cards removed by frozen hands + board; recomputed only when freeze state changes.
    array<bool, 52> frozen_dead_{};
};
