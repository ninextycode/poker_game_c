#include "round_view/canonical_form_cards.h"
#include <algorithm>
#include <array>

using namespace std;

const array<array<int, 4>, 24> CanonicalFormCards::suit_relabels = {{
    {0, 1, 2, 3},
    {0, 1, 3, 2},
    {0, 2, 1, 3},
    {0, 2, 3, 1},
    {0, 3, 1, 2},
    {0, 3, 2, 1},
    {1, 0, 2, 3},
    {1, 0, 3, 2},
    {1, 2, 0, 3},
    {1, 2, 3, 0},
    {1, 3, 0, 2},
    {1, 3, 2, 0},
    {2, 0, 1, 3},
    {2, 0, 3, 1},
    {2, 1, 0, 3},
    {2, 1, 3, 0},
    {2, 3, 0, 1},
    {2, 3, 1, 0},
    {3, 0, 1, 2},
    {3, 0, 2, 1},
    {3, 1, 0, 2},
    {3, 1, 2, 0},
    {3, 2, 0, 1},
    {3, 2, 1, 0}
}};

vector<uint8_t> CanonicalFormCards::cardsToCanonicalForm(const vector<int>& cards) {
    vector<uint8_t> uint8_cards;
    uint8_cards.reserve(cards.size());
    for (int card : cards) {
        uint8_cards.push_back(uint8_t(card));
    }
    return cardsToCanonicalForm(uint8_cards);
}

vector<uint8_t> CanonicalFormCards::cardsToCanonicalForm(const vector<uint8_t>& cards) {
    uint64_t smallest_form_id = getCardsFormId(relabelSuits(cards, suit_relabels[0]));
    vector<uint8_t> smallest_form_cards = relabelSuits(cards, suit_relabels[0]);
    for (int suit_relabel_idx = 1; suit_relabel_idx < 24; suit_relabel_idx++) {
        vector<uint8_t> canonical_cards = relabelSuits(cards, suit_relabels[suit_relabel_idx]);
        uint64_t canonical_form_id = getCardsFormId(canonical_cards);
        if (canonical_form_id < smallest_form_id) {
            smallest_form_id = canonical_form_id;
            smallest_form_cards = std::move(canonical_cards);
        }
    }
    return smallest_form_cards;
}

CanonicalFormCards::CanonicalFormCards(const vector<uint8_t>& cards) :
    original_cards_(cards),
    canonical_form_cards_(cardsToCanonicalForm(cards)) 
{}

CanonicalFormCards::CanonicalFormCards(const vector<int>& cards)  {
    vector<uint8_t> uint8_cards;
    uint8_cards.reserve(cards.size());
    for (int card : cards) {
        uint8_cards.push_back(uint8_t(card));
    }
    original_cards_ = uint8_cards;
    canonical_form_cards_ = cardsToCanonicalForm(uint8_cards);
}

const vector<uint8_t>& CanonicalFormCards::getOriginalCards() const {
    return original_cards_;
}

const vector<uint8_t>& CanonicalFormCards::getCanonicalFormCards() const {
    return canonical_form_cards_;
}

vector<uint8_t> CanonicalFormCards::relabelSuits(const vector<uint8_t>& cards, const array<int, 4>& suit_relabel) {
    vector<uint8_t> relabeled_cards;
    relabeled_cards.reserve(cards.size());
    for (uint8_t card : cards) {
        uint8_t rank = card / 4;
        int suit = card % 4;
        uint8_t new_suit = suit_relabel[suit];
        uint8_t new_card = rank * 4 + new_suit;
        relabeled_cards.push_back(new_card);
    }
    // sort hand
    if (relabeled_cards.size() >= 2) {
        std::sort(relabeled_cards.begin(), relabeled_cards.begin() + 2);
    }
    // sort first 3 community cards - flop
    if (relabeled_cards.size() >= 5) {
        std::sort(relabeled_cards.begin() + 2, relabeled_cards.begin() + 5);
    }
    return relabeled_cards;
}

uint64_t CanonicalFormCards::getCardsFormId(const vector<uint8_t>& cards) {
    uint64_t form_id = 0;
    for (int card : cards) {
        form_id *= 52;
        form_id += uint64_t(card);
    }
    return form_id;
}