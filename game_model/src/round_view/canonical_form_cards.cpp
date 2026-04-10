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
    vector<uint8_t> smallest_form_cards = relabelSuitsHandBoard(cards, suit_relabels[0], canonical_form_type);
    uint64_t smallest_form_id = getCardsFormId(
        smallest_form_cards.data(), smallest_form_cards.size());
    for (int suit_relabel_idx = 1; suit_relabel_idx < 24; suit_relabel_idx++) {
        vector<uint8_t> canonical_cards = relabelSuitsHandBoard(cards, suit_relabels[suit_relabel_idx], canonical_form_type);
        uint64_t canonical_form_id = getCardsFormId(
            canonical_cards.data(), canonical_cards.size());
        if (canonical_form_id < smallest_form_id) {
            smallest_form_id = canonical_form_id;
            smallest_form_cards = std::move(canonical_cards);
        }
    }
    return smallest_form_cards;
}


vector<uint8_t> CanonicalFormCards::cardBlocksToCanonicalForm(
    const vector<uint8_t>& cards,
    const vector<int> block_starts
) {
    vector<uint8_t> smallest_form_cards = relabelSuitsInBlocks(cards, block_starts, suit_relabels[0]);
    uint64_t smallest_form_id = getCardsFormId(smallest_form_cards.data(), smallest_form_cards.size());
    
    for (int suit_relabel_idx = 1; suit_relabel_idx < 24; suit_relabel_idx++) {
        vector<uint8_t> relabeled_blocks = relabelSuitsInBlocks(
            cards, block_starts, suit_relabels[suit_relabel_idx]
        );
        uint64_t relabeled_form_id = getCardsFormId(relabeled_blocks.data(), relabeled_blocks.size());
        if (relabeled_form_id < smallest_form_id) {
            smallest_form_id = relabeled_form_id;
            smallest_form_cards = std::move(relabeled_blocks);
        }
    }

    return smallest_form_cards;
}

CanonicalFormCards::RelabeledHandsAndBoard CanonicalFormCards::handsAndBoardToCanonical(
    const vector<Hand>& hands_in,
    const vector<uint8_t>& community_cards,
    CanonicalFormType canonical_form_type
) {
    vector<Hand> hands(hands_in.begin(), hands_in.end());

    auto combinedFormId = [](const vector<RelabeledHand>& rh, const vector<uint8_t>& relabeled_board) {
        uint64_t id = getHandsFormId(rh);
        for (uint8_t c : relabeled_board) {
            id *= 52;
            id += c;
        }
        return id;
    };

    vector<RelabeledHand> canonical_rh = relabelSuitsInHands(hands, suit_relabels[0]);
    

    vector<int> block_starts;
    if (canonical_form_type == CanonicalFormType::STAGE_DEPENDENT) {
        block_starts = {0, 3, 4};  // flop, turn, river
    }

    vector<uint8_t> canonical_board = relabelSuitsInBlocks(community_cards, block_starts, suit_relabels[0]);
    uint64_t smallest_form_id = combinedFormId(canonical_rh, canonical_board);

    for (int suit_relabel_idx = 1; suit_relabel_idx < 24; suit_relabel_idx++) {
        vector<RelabeledHand> rh = relabelSuitsInHands(hands, suit_relabels[suit_relabel_idx]);
        vector<uint8_t> board = relabelSuitsInBlocks(community_cards, block_starts, suit_relabels[suit_relabel_idx]);
        uint64_t id = combinedFormId(rh, board);
        if (id < smallest_form_id) {
            smallest_form_id = id;
            canonical_rh = std::move(rh);
            canonical_board = std::move(board);
        }
    }

    return RelabeledHandsAndBoard{canonical_rh, canonical_board};
}

bool CanonicalFormCards::isCanonicalHandsAndBoard(
    const RelabeledHandsAndBoard& canon,
    const vector<Hand>& hands,
    const vector<uint8_t>& community_cards
) {
    if (canon.community_cards != community_cards) {
        return false;
    }
    if (canon.hands.size() != hands.size()) {
        return false;
    }
    for (size_t i = 0; i < hands.size(); ++i) {
        if (canon.hands[i].hand != hands[i]) {
            return false;
        }
    }
    return true;
}

bool CanonicalFormCards::isCanonicalHandsAndBoard(
    const vector<Hand>& hands,
    const vector<uint8_t>& community_cards,
    CanonicalFormType canonical_form_type
) {
    return isCanonicalHandsAndBoard(
        handsAndBoardToCanonical(hands, community_cards, canonical_form_type),
        hands,
        community_cards
    );
}

vector<uint8_t> CanonicalFormCards::relabelSuitsHandBoard(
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


void CanonicalFormCards::relabelSuitsInBlock(
    uint8_t* cards, size_t size, 
    const array<uint8_t, 4>& suit_relabel,
    bool sort
) {
    for (size_t i = 0; i < size; i++) {
        uint8_t card = cards[i];
        uint8_t rank = card / 4;
        uint8_t suit = card % 4;
        uint8_t new_suit = suit_relabel[suit];
        uint8_t new_card = rank * 4 + new_suit;
        cards[i] = new_card;
    }

    if (sort) {
        std::sort(cards, cards + size);
    }
}


vector<CanonicalFormCards::RelabeledHand> CanonicalFormCards::relabelSuitsInHands(
    const vector<Hand>& hands,
    const array<uint8_t, 4>& suit_relabel
) {
    vector<RelabeledHand> relabeled;
    relabeled.reserve(hands.size());
    for (size_t i = 0; i < hands.size(); i++) {
        vector<uint8_t> hand_block(hands[i].begin(), hands[i].end());
        relabelSuitsInBlock(hand_block.data(), hand_block.size(), suit_relabel);
        Hand h = {hand_block[0], hand_block[1]};
        relabeled.push_back({
            h, static_cast<int>(i),
            getCardsFormId(h.data(), 2)
        });
    }
    std::sort(relabeled.begin(), relabeled.end(), [](const RelabeledHand& a, const RelabeledHand& b) {
        return a.hand_id < b.hand_id;
    });
    return relabeled;
}

uint64_t CanonicalFormCards::getHandsFormId(const vector<RelabeledHand>& relabeled_hands) {
    uint64_t form_id = 0;
    for (const RelabeledHand& hand : relabeled_hands) {
        form_id *= (52 * 52);
        form_id += hand.hand_id;
    }
    return form_id;
}

vector<uint8_t> CanonicalFormCards::relabelSuitsInBlocks(
    const vector<uint8_t>& cards,
    const vector<int> block_starts,
    const array<uint8_t, 4>& suit_relabel,
    bool sort
) {
    if (cards.size() == 0) { return {}; }
    
    vector<int> full_block_starts;

    size_t start_idx = 0;
    if (block_starts.size() == 0 || block_starts[0] != 0) {
        full_block_starts.push_back(0);
        start_idx = 0;
    }

    for (size_t i = start_idx; i < block_starts.size(); i++) {
        int block_start = block_starts[i];
        if (block_start > static_cast<int>(cards.size())) { break; }
        full_block_starts.push_back(block_start);
    }

    if (full_block_starts.back() != static_cast<int>(cards.size())) {
        full_block_starts.push_back(cards.size());
    }

    vector<uint8_t> relabeled_cards(cards);
    for (size_t i = 0; i < full_block_starts.size() - 1; i++) {
        int start = full_block_starts[i];
        int end = full_block_starts[i + 1];
        relabelSuitsInBlock(relabeled_cards.data() + start, end - start, suit_relabel, sort);
    }

    return relabeled_cards;
}

uint64_t CanonicalFormCards::getCardsFormId(const uint8_t* cards, size_t size) {
    uint64_t form_id = 0;
    for (size_t i = 0; i < size; i++) {
        form_id *= 52;
        form_id += uint64_t(cards[i]);
    }
    return form_id;
}


uint64_t CanonicalFormCards::getCardBlocksFormId(const vector<vector<uint8_t>>& card_blocks) {
    // max 11 cards total supported
    uint64_t form_id = 0;
    for (const vector<uint8_t>& card_block : card_blocks) {
        form_id *= 52;
        form_id += getCardsFormId(card_block.data(), card_block.size());
    }
    return form_id;
}

uint64_t CanonicalFormCards::getHandsFormId(const vector<Hand>& hands) {
    uint64_t form_id = 0;
    for (const Hand& hand : hands) {
        uint64_t hand_id = getCardsFormId(hand.data(), 2);
        form_id *= (52 * 52);
        form_id += hand_id;
    }
    return form_id;
}