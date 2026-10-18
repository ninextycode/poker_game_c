#pragma once

#include "community_cards.h"
#include "hand_data/stage.h"

#include <array>
#include <cstdint>
#include <span>

using namespace std;

class CollapseFlopsBoardIt {
/*
    Iterate over all possible community cards for a given stage.
    The fixed community cards are kept as a prefix of every board, the remaining
    cards are drawn from the rest of the deck.

    Flops differing only up to reordering are collapsed into a
    single entry: drawn flop cards are always emitted in ascending order.
    The turn and the river are positions of their own, so they are drawn freely and may
    be lower than the flop cards: 3,4,5,2 and 2,3,4,5 are both valid and distinct boards
    (they hold different turn cards)
    4,3,2,5 is never emitted - it is included in the form of 2,3,4,5).

    Dead cards are never dealt to the board: they are removed from the deck the drawn
    cards come from. Pass the cards held by the players there.

    fixed_community_cards must hold a whole number of stages: 0, 3, 4 or 5 cards.
*/
public:
    CollapseFlopsBoardIt(
        span<const uint8_t> fixed_community_cards,
        Stage stage=Stage::RIVER,
        span<const uint8_t> dead_cards={}
    );

    bool hasNext() const;

    // Full board of the stage: fixed prefix followed by the drawn cards.
    CommunityCards next();

    // Cards drawn by the last next() call.
    span<const uint8_t> drawnCards() const;

    inline Stage stage() const { return stage_; }
    // Number of boards the iterator yields in total.
    inline size_t nBoards() const { return n_boards_; }
    // Number of boards already returned by next().
    inline size_t index() const { return index_; }
private:
    // Move the drawn cards on to the next board, or clear has_next_ once they are used up.
    void advance();
    // Put the lowest deck index valid at drawn position pos, given the positions before it.
    bool setLowest(uint8_t pos);
    // Put the lowest deck index valid at drawn position pos that is >= from_deck_idx.
    bool setNext(uint8_t pos, uint8_t from_deck_idx);
    // Whether a drawn position before pos already holds this deck index.
    bool isUsedByEarlier(uint8_t pos, uint8_t deck_idx) const;

    Stage stage_;
    uint8_t n_board_cards_ = 0;           // cards the stage holds
    uint8_t n_fixed_cards_ = 0;           // board cards taken from the fixed prefix
    uint8_t n_drawn_cards_ = 0;           // board cards drawn from the deck
    uint8_t n_ascending_flop_cards_ = 0;  // leading drawn cards forming the collapsed flop: 3 or 0
    uint8_t n_free_cards_ = 0;            // cards the prefix and the dead cards leave in the deck
    bool has_next_ = false;

    CommunityCards board_;                // fixed prefix, then the drawn cards
    array<uint8_t, 5> drawn_deck_idx_{};  // deck index held by each drawn position
    array<uint8_t, 52> free_deck_{};      // cards that may still be dealt, ascending

    size_t index_ = 0;
    size_t n_boards_ = 0;
};
