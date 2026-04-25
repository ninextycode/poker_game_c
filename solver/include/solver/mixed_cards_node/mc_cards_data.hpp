#pragma once

#include "solver/mixed_cards_node/mc_cards_data.h"


namespace mixed_cards {

// Maps cards_index_ordered_fetch to actual card ids (0..51).
// Treat cards_index_ordered_fetch as a sequence of ranks in a shrinking deck: after each pick,
// that card is removed, and the next number is a 0-based index into what is left
// (only among cards still alive for this deal sequence).
// dead_cards_mask marks cards already out of play before this sequence.
// Returns cards in the same order as the inputs.
template<size_t N>
array<uint8_t, N> getAliveCardsByIndex(
    const array<uint8_t, N>& cards_index_ordered_fetch,
    const array<bool, 52>& dead_cards_mask
) {
    array<uint8_t, N> cards_true_index;

    for (size_t fetch_idx = 0; fetch_idx < N; ++fetch_idx) {
        uint8_t card_index_fetch = cards_index_ordered_fetch[fetch_idx];
        for (size_t prev_fetch_idx = 0; prev_fetch_idx < fetch_idx; ++prev_fetch_idx) {
            if (cards_true_index[prev_fetch_idx] <= card_index_fetch) {
                ++card_index_fetch;
            }
        }
        cards_true_index[fetch_idx] = card_index_fetch;
    }

    array<int, 52> out_idx_for_alive_rank;
    out_idx_for_alive_rank.fill(-1);
    for (size_t i = 0; i < cards_true_index.size(); ++i) {
        out_idx_for_alive_rank[cards_true_index[i]] = int(i);
    }

    array<uint8_t, N> fetched_alive_cards;
    fetched_alive_cards.fill(Card::NOT_SET);
    uint8_t alive_card_index = 0;
    for (uint8_t card = 0; card < 52; ++card) {
        if (dead_cards_mask[card]) {
            continue;
        }
        int out_idx = out_idx_for_alive_rank[alive_card_index];
        if (out_idx >= 0) {
            fetched_alive_cards[out_idx] = card;
        }
        ++alive_card_index;
    }

    return fetched_alive_cards;
}

}  // namespace mixed_cards
