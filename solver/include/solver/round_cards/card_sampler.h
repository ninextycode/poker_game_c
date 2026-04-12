#pragma once

#include "hand_data/hand.h"
#include "solver/round_cards/hand_range.h"
#include "solver/rng.h"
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
    // nullopt range means uniform over the alive cards after the 
    // non-nullopt hands are sampled
    // nullopt will *not* participate in the common sampling 
    // with rejection of non-disjoint hands samples
    // nullopt is sampled after the joint non-nullopt sample
    explicit CardSampler(vector<optional<HandRange>> player_ranges, uint64_t seed);
    explicit CardSampler(int n_players, uint64_t seed);

    void seed(uint64_t s);

    void sampleRoundCards(vector<Hand>& hands, array<uint8_t, 5>& community_cards);

    void freezeHand(int player_idx, const Hand& hand);
    void freezeFlop(const array<uint8_t, 3>& flop);
    void freezeTurn(uint8_t turn);
    void freezeRiver(uint8_t river);
    void unfreezeAll();

private:
    static void markDead(array<bool, 52>& dead, uint8_t card);
    void rebuildFrozenDead();

    void sampleRoundCardsUniform(
        const array<bool, 52>& dead_before_hands,
        vector<Hand>& hands,
        array<uint8_t, 5>& community_cards
    );
    void sampleRoundCardsOneRangeRestUniform(
        const array<bool, 52>& dead_before_hands,
        int restricted_seat,
        vector<Hand>& hands,
        array<uint8_t, 5>& community_cards
    );
    void sampleRoundCardsProductReject(
        const array<bool, 52>& dead_before_hands,
        vector<Hand>& hands,
        array<uint8_t, 5>& community_cards
    );

    void sampleCommunityNoDead(array<bool, 52>& dead, array<uint8_t, 5>& community_cards);

    Hand sampleHandNoDead(const HandRange& range, const array<bool, 52>& dead);
    Hand sampleUniformHandNoDead(const array<bool, 52>& dead);
    uint8_t sampleRandomCard(const array<bool, 52>& dead);

    static bool handUsesDeadCard(const Hand& hand, const array<bool, 52>& dead);
    static bool areHandsDisjoint(const vector<Hand>& hands, const vector<bool>& check_hand_mask);

    rng::SplitMix64 rng_;
    vector<optional<HandRange>> player_ranges_;
    int n_players_;
    vector<optional<Hand>> frozen_hands_;
    optional<array<uint8_t, 3>> frozen_;
    optional<uint8_t> frozen_turn_;
    optional<uint8_t> frozen_river_;

    // Cards removed by frozen hands + board; recomputed only when freeze state changes.
    array<bool, 52> frozen_dead_{};
};
