#pragma once

#include "solver/game_node/round_node.h"
#include "solver/round_cards/round_cards.h"
#include <memory>
#include "round_view/action_history.h"

using namespace std;



class CardStorage {
public:
    CardStorage() { frozen_flop_cards_.fill(Card::NOT_SET); }

    void setFlop(array<uint8_t, 3> flop) {
        for (uint8_t card : getFlop()) { dead_cards_mask_[card] = false; }
        frozen_flop_cards_ = std::move(flop);
        for (uint8_t card : getFlop()) { dead_cards_mask_[card] = true; }
    }
    void setHands(vector<Hand> hands) {
        for (const Hand& hand : hands) { labelHandCardsDead(hand, false); }
        sampled_hands_ = std::move(hands);
        for (const Hand& hand : sampled_hands_) { labelHandCardsDead(hand, true); }
    }

    const Hand& getHand(int player_index) const { return sampled_hands_[player_index]; }
    const array<uint8_t, 3>& getFlop() const { return frozen_flop_cards_; }

    const array<bool, 52>& getDeadCardsMask() const { return dead_cards_mask_; }

private:
    void labelHandCardsDead(const Hand& hand, bool dead) {
        for (uint8_t card : hand) { dead_cards_mask_[card] = dead; }
    }

    vector<Hand> sampled_hands_;
    array<uint8_t, 3> frozen_flop_cards_;
    array<bool, 52> dead_cards_mask_;
};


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
            // if now we are pulling a card that is in place or after one of
            // the already-pulled cards, adjust the index of the new fetch by +1
            // only prior picks (indices < fetch_idx): 
            // the rest of cards_true_index is not filled yet
            if (cards_true_index[prev_fetch_idx] <= card_index_fetch) { ++card_index_fetch; }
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
        if (dead_cards_mask[card]) { continue; }
        int out_idx = out_idx_for_alive_rank[alive_card_index];
        if (out_idx >= 0) { fetched_alive_cards[out_idx] = card; }
        ++alive_card_index;
    }

    return fetched_alive_cards;
}



class MixedCardsRoundNode {
public:
    MixedCardsRoundNode();
};


class MCDecisionNode {
public:
    MCDecisionNode();

    vector<uint8_t> getCanonicalCards() const;
    const RoundActions& getActionHistory() const;

private:
    RoundActions action_history_;

    shared_ptr<Hand> sampled_hand_;
    shared_ptr<array<uint8_t, 3>> frozen_flop_cards_;
    uint8_t turn_card_live_index_ = Card::NOT_SET;
    uint8_t river_card_live_index_ = Card::NOT_SET;
};

class MCChanceNode {
public:
    MCChanceNode();
};

class MCTerminalNode {
public:
    MCTerminalNode();

private:
    vector<shared_ptr<Hand>> sampled_hands_;
    shared_ptr<array<uint8_t, 3>> frozen_flop_cards_;
    uint8_t turn_card_live_index_;
    uint8_t river_card_live_index_;
};



