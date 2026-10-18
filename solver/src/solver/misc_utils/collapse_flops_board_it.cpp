#include "solver/misc_utils/collapase_flops_board_it.h"

#include <stdexcept>


using namespace std;


CollapseFlopsBoardIt::CollapseFlopsBoardIt(
    span<const uint8_t> fixed_community_cards,
    Stage stage,
    span<const uint8_t> dead_cards
)
    : stage_(stage), n_board_cards_(uint8_t(nCardsOnStage(stage))), board_(nCardsOnStage(stage)) {

    n_fixed_cards_ = uint8_t(fixed_community_cards.size());
    if (n_fixed_cards_ != 0 && n_fixed_cards_ != 3 && n_fixed_cards_ != 4 && n_fixed_cards_ != 5) {
        throw invalid_argument("CollapseFlopsBoardIt: wrong fixed_community_cards size");
    }
    if (n_fixed_cards_ > n_board_cards_) {
        throw invalid_argument(
            "CollapseFlopsBoardIt: more fixed community cards than " + to_string(stage) + " holds"
        );
    }

    array<bool, 52> is_fixed{};
    for (uint8_t i = 0; i < n_fixed_cards_; i++) {
        uint8_t card = fixed_community_cards[i];
        if (card >= 52) {
            throw invalid_argument("CollapseFlopsBoardIt: invalid fixed community card");
        }
        if (is_fixed[card]) {
            throw invalid_argument("CollapseFlopsBoardIt: duplicate fixed community card");
        }
        is_fixed[card] = true;
        board_.data()[i] = card;
    }

    // dead cards are simply kept out of the deck the board is drawn from;
    // repeating one is harmless, but a dead card already on the board is a contradiction
    array<bool, 52> is_dead{};
    for (uint8_t card : dead_cards) {
        if (card >= 52) {
            throw invalid_argument("CollapseFlopsBoardIt: invalid dead card");
        }
        if (is_fixed[card]) {
            throw invalid_argument("CollapseFlopsBoardIt: dead card is on the fixed board");
        }
        is_dead[card] = true;
    }

    for (uint8_t card = 0; card < 52; card++) {
        if (!is_fixed[card] && !is_dead[card]) {
            free_deck_[n_free_cards_++] = card;
        }
    }

    n_drawn_cards_ = uint8_t(n_board_cards_ - n_fixed_cards_);
    // the flop is drawn as a set, every later card is a position of its own
    n_ascending_flop_cards_ = (n_fixed_cards_ == 0 && n_board_cards_ >= 3) ? 3 : 0;

    has_next_ = true;
    for (uint8_t pos = 0; pos < n_drawn_cards_; pos++) {
        if (!setLowest(pos)) {
            has_next_ = false;
            break;
        }
    }

    // C(n_free_cards_, n_ascending_flop_cards_) flops, then one ordered card per later position;
    // too many dead cards leave no board at all, and has_next_ is already false
    n_boards_ = 0;
    if (has_next_) {
        n_boards_ = 1;
        for (uint8_t i = 0; i < n_ascending_flop_cards_; i++) {
            n_boards_ = n_boards_ * (n_free_cards_ - i) / (i + 1);
        }
        for (uint8_t i = n_ascending_flop_cards_; i < n_drawn_cards_; i++) {
            n_boards_ *= (n_free_cards_ - i);
        }
    }
}

bool CollapseFlopsBoardIt::hasNext() const {
    return has_next_;
}

CommunityCards CollapseFlopsBoardIt::next() {
    if (!has_next_) {
        throw out_of_range("CollapseFlopsBoardIt::next: no cards left");
    }

    for (uint8_t pos = 0; pos < n_drawn_cards_; pos++) {
        board_.data()[n_fixed_cards_ + pos] = free_deck_[drawn_deck_idx_[pos]];
    }
    advance();
    index_++;

    return board_;
}

span<const uint8_t> CollapseFlopsBoardIt::drawnCards() const {
    return span<const uint8_t>(board_.data() + n_fixed_cards_, n_drawn_cards_);
}

bool CollapseFlopsBoardIt::isUsedByEarlier(uint8_t pos, uint8_t deck_idx) const {
    for (uint8_t earlier_pos = 0; earlier_pos < pos; earlier_pos++) {
        if (drawn_deck_idx_[earlier_pos] == deck_idx) {
            return true;
        }
    }
    return false;
}

bool CollapseFlopsBoardIt::setNext(uint8_t pos, uint8_t from_deck_idx) {
    if (pos < n_ascending_flop_cards_) {
        // a flop card stays above the flop card before it, so it only has to leave
        // deck room for the flop cards after it
        int n_flop_cards_after = int(n_ascending_flop_cards_) - int(pos);
        if (int(from_deck_idx) > int(n_free_cards_) - n_flop_cards_after) {
            return false;
        }
        drawn_deck_idx_[pos] = from_deck_idx;
        return true;
    }

    // a turn or river card is free to take any card not drawn before it
    for (uint8_t deck_idx = from_deck_idx; deck_idx < n_free_cards_; deck_idx++) {
        if (!isUsedByEarlier(pos, deck_idx)) {
            drawn_deck_idx_[pos] = deck_idx;
            return true;
        }
    }
    return false;
}

bool CollapseFlopsBoardIt::setLowest(uint8_t pos) {
    // a flop card starts right above its predecessor, a turn or river card starts at the
    // bottom of the deck and may therefore be lower than the flop cards
    uint8_t lowest_deck_idx = (pos > 0 && pos < n_ascending_flop_cards_)
        ? uint8_t(drawn_deck_idx_[pos - 1] + 1)
        : 0;
    return setNext(pos, lowest_deck_idx);
}

void CollapseFlopsBoardIt::advance() {
    // odometer over the drawn positions: raise the rightmost position that can be raised,
    // then refill the positions after it with the lowest cards still available
    int pos = int(n_drawn_cards_) - 1;
    while (pos >= 0) {
        if (!setNext(uint8_t(pos), uint8_t(drawn_deck_idx_[pos] + 1))) {
            pos--;
            continue;
        }

        bool refilled = true;
        for (uint8_t later_pos = uint8_t(pos + 1); later_pos < n_drawn_cards_; later_pos++) {
            if (!setLowest(later_pos)) {
                refilled = false;
                break;
            }
        }
        if (refilled) {
            return;
        }
        // no deck room after pos: keep raising pos itself instead of stepping back
    }

    // every board is used up; with no drawn cards the fixed prefix was the only board
    has_next_ = false;
}
