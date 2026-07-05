#pragma once

#include "hand_data/hand.h"
#include "solver/round_cards/hand_range.h"
#include "solver/misc_utils/rng.h"
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

using namespace std;


/**
 * SimpleCardSampler — model of a 52-card deck.
 *
 * Available cards are bits 0..51 of a single uint64_t, so every operation is
 * one or two instructions on the mask:
 *   - burn/reset card:   AND/OR with a bit
 *   - resetAllCards:     store a constant
 *   - sampleRandomCard:  popcount + bounded rand + PDEP + tzcnt (O(1), branchless)
 *
 * sampleRandomCard() draws WITHOUT replacement (the drawn card is removed
 * from the deck, like a real deal). For with-replacement sampling, delete
 * the single `deck_ ^= bit;` line.
 *
 * Precondition: at least one card must be available when sampling.
 */
class SimpleCardSampler {
public:
    explicit SimpleCardSampler(uint64_t seed);
    void seed(uint64_t s);

    void burnCard(uint8_t card);
    void burnCards(span<const uint8_t> cards);
    void resetCard(uint8_t card);
    void resetCards(span<const uint8_t> cards);

    /** Restore all 52 cards (keeps the RNG stream). */
    void resetAllCards();

    unsigned cardsRemaining() const;

    /**
     * Uniformly sample one card from the deck.
     * O(1): no rejection loop, no per-card scan.
     */
    uint8_t sampleRandomCard(bool burn = true);

    /**
     * Fill cards with random available cards. With burn=true, draws are
     * distinct and removed from the deck. With burn=false, sampling is with
     * replacement and repeated cards are possible.
     */
    void sampleCards(span<uint8_t> cards, bool burn = true);

    /** Fixed-size convenience overload; see the span overload for semantics. */
    template <size_t N>
    array<uint8_t, N> sampleCards(bool burn = true) {
        static_assert(N <= 52, "cannot deal more than 52 cards");
        array<uint8_t, N> cards;
        sampleCards(cards, burn);
        return cards;
    }
    
private:
    static constexpr uint64_t kFullDeck = (1ULL << 52) - 1;
    
    rng::SplitMix64 rng_;
    uint64_t deck_bits_;
};


/**
 * Random dealing: weighted ranges, uniform by player index, board runout.
 * RoundCards is storage + canonicals only.
 * Zero players is allowed: sampleRoundCards yields empty hands and a full board (respecting freezes).
 */

class CardSampler {
public:
    // nullopt range means dead players. seed is always explicit
    explicit CardSampler(vector<optional<HandRange>> player_ranges, uint64_t seed);

    // all ranges are uniform
    explicit CardSampler(int n_players, uint64_t seed);

    void seed(uint64_t s);

    void setDeadCards(const vector<uint8_t>& dead_cards);

    void sampleCards(vector<Hand>& hands, vector<uint8_t>& community_cards);

    void sampleHands(vector<Hand>& hands);

    void sampleCommunityCards(vector<uint8_t>& community_cards);

    void freezeCards(
        const vector<Hand>& hands,
        const vector<uint8_t>& community_cards
    );

    void freezeHand(int player_idx, const Hand& hand);
    void freezeFlop(const array<uint8_t, 3>& flop);
    void freezeTurn(uint8_t turn);
    void freezeRiver(uint8_t river);
    void unfreezeAll();

private:
    static void markDead(array<bool, 52>& dead, uint8_t card);
    void rebuildDeadMap();

    void setFrozenHands(vector<Hand>& hands);
    void setHandsCounts();

    void sampleHands(
        array<bool, 52>& dead,
        vector<Hand>& hands
    );

    void assignHandsFrozen(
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

    void sampleCommunityInternal(array<bool, 52>& dead, vector<uint8_t>& community_cards);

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
    int n_alive_players_;
    int n_dead_players_;
    int first_ranged_player_;
    vector<optional<Hand>> frozen_hands_;
    optional<array<uint8_t, 3>> frozen_flop_;
    optional<uint8_t> frozen_turn_;
    optional<uint8_t> frozen_river_;

    vector<uint8_t> dead_cards_;

    // Cards removed by frozen hands + board; recomputed only when freeze state changes.
    array<bool, 52> dead_map_{};
};
