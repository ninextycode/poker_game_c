#pragma once

#include <cstdint>
#include <vector>
#include <cassert>
#include "combination_dist.h"       
#include "ompeval/CardRange.h"

using namespace std;


namespace utils {
    inline vector<uint8_t> getFullDeck() {
        vector<uint8_t> deck(52);
        for (uint8_t i = 0; i < 52; ++i) {
            deck[i] = i;
        }
        return deck;
    }
    const inline vector<uint8_t> full_deck = getFullDeck();

    void flagBurnedCards(vector<bool>& dead, const vector<uint8_t>& burned);

    // Unordered 2-card combination index in [0, 1325]
    inline uint16_t handIdx(uint8_t a, uint8_t b) {
        assert(a != b); // must be two different cards
        if (a > b) std::swap(a, b);
        // a<b guaranteed by construction
        uint16_t a16 = a;
        uint16_t b16 = b;
        return a16 + b16 * (b16 - 1) / 2;
    }

    void generateCombinations(
        vector<vector<uint8_t>>& combinations,
        size_t n_cards_needed,
        const vector<bool>& burned_cards_mask = {},
        const vector<uint8_t>& card_deck = full_deck,
        size_t start_idx = 0,
        vector<uint8_t> current_combination = {}
    );

    // Compute distribution of possible 5-card hand ordinals given hero's two hole cards,
    // and an optional partial board (0..5 cards) and burned cards.
    CombinationDist computeHandIdDistribution(
        const vector<uint8_t>& hero,
        const vector<uint8_t>& board = {},
        const vector<uint8_t>& burned = {}
    );

    vector<double> computeHandEquityDistribution(
        const vector<uint8_t>& hero,
        const vector<uint8_t>& board = {},
        const vector<uint8_t>& burned = {}
    );

    vector<double> computeHandEquityDistributionV2(
        const vector<uint8_t>& hero,
        const vector<uint8_t>& board = {},
        const vector<uint8_t>& burned = {}
    );

    vector<double> computeHandEquityVsClusters(
        const vector<uint8_t>& hero,
        const vector<ompeval::CardRange>& cluster_ranges,
        const array<uint8_t, 5>& board
    );
}