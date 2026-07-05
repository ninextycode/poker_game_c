#include "solver/round_cards/generate_combinations.h"

#include <stdexcept>

void flagBurnedCards(vector<bool>& dead, const vector<uint8_t>& burned) {
    for (uint8_t c : burned) {
        if (c >= 52) {
            throw runtime_error("invalid card in burned vector");
        }
        if (dead[c]) {
            throw runtime_error("card used twice in burned vector");
        }
        dead[c] = true;
    }
}

void generateCombinations(
    vector<vector<uint8_t>>& combinations,
    size_t n_cards_needed,
    const vector<bool>& burned_cards_mask,
    const vector<uint8_t>& card_deck,
    size_t start_idx,
    vector<uint8_t> current_combination
) {
    if (n_cards_needed == 0) {
        combinations.push_back(current_combination);
        return;
    }
    if (n_cards_needed > card_deck.size() - start_idx) {
        return;
    }
    for (size_t i = start_idx; i < card_deck.size() - (n_cards_needed - 1); i++) {
        uint8_t card = card_deck[i];
        if (burned_cards_mask.size() > card && burned_cards_mask[card]) {
            continue;
        }
        current_combination.push_back(card);
        generateCombinations(
            combinations,
            n_cards_needed - 1,
            burned_cards_mask,
            card_deck,
            i + 1,
            current_combination
        );
        current_combination.pop_back();
    }
}
