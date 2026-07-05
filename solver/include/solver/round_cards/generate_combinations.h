#pragma once

#include <cstdint>
#include <vector>

using namespace std;

inline vector<uint8_t> getFullDeck() {
    vector<uint8_t> deck(52);
    for (uint8_t i = 0; i < 52; ++i) {
        deck[i] = i;
    }
    return deck;
}

const inline vector<uint8_t> full_deck = getFullDeck();

void flagBurnedCards(vector<bool>& dead, const vector<uint8_t>& burned);

void generateCombinations(
    vector<vector<uint8_t>>& combinations,
    size_t n_cards_needed,
    const vector<bool>& burned_cards_mask = {},
    const vector<uint8_t>& card_deck = full_deck,
    size_t start_idx = 0,
    vector<uint8_t> current_combination = {}
);
