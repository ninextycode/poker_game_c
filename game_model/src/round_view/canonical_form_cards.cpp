#include "round_view/canonical_form_cards.h"
#include <algorithm>
#include <array>
#include <stdexcept>

using namespace std;

const array<array<uint8_t, 4>, 24> CanonicalFormCards::suit_relabels = {{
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

vector<uint8_t> CanonicalFormCards::cardsToCanonicalForm(
    const vector<uint8_t>& cards, CanonicalFormType canonical_form_type
) {
    uint64_t smallest_form_id = getCardsFormId(relabelSuits(cards, suit_relabels[0], canonical_form_type));
    vector<uint8_t> smallest_form_cards = relabelSuits(cards, suit_relabels[0], canonical_form_type);
    for (int suit_relabel_idx = 1; suit_relabel_idx < 24; suit_relabel_idx++) {
        vector<uint8_t> canonical_cards = relabelSuits(cards, suit_relabels[suit_relabel_idx], canonical_form_type);
        uint64_t canonical_form_id = getCardsFormId(canonical_cards);
        if (canonical_form_id < smallest_form_id) {
            smallest_form_id = canonical_form_id;
            smallest_form_cards = std::move(canonical_cards);
        }
    }
    return smallest_form_cards;
}

vector<uint8_t> CanonicalFormCards::relabelSuits(
    const vector<uint8_t>& cards, const array<uint8_t, 4>& suit_relabel,
    CanonicalFormType canonical_form_type
) {
    vector<uint8_t> relabeled_cards;
    relabeled_cards.reserve(cards.size());
    for (uint8_t card : cards) {
        uint8_t rank = card / 4;
        uint8_t suit = card % 4;
        uint8_t new_suit = suit_relabel[suit];
        uint8_t new_card = rank * 4 + new_suit;
        relabeled_cards.push_back(new_card);
    }
    
    // sort hand
    if (relabeled_cards.size() >= 2) {
        std::sort(relabeled_cards.begin(), relabeled_cards.begin() + 2);
    }
    
    if (canonical_form_type == CanonicalFormType::STAGE_DEPENDENT) {
        // sort first 3 community cards - flop
        if (relabeled_cards.size() >= 5) {
            std::sort(relabeled_cards.begin() + 2, relabeled_cards.begin() + 5);
        }
    } else if (canonical_form_type == CanonicalFormType::STAGE_INDEPENDENT) {
        // sort all community cards
        if (relabeled_cards.size() >= 2) {
            std::sort(relabeled_cards.begin() + 2, relabeled_cards.end());
        }
    } else {
        throw invalid_argument("Invalid canonical form type");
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