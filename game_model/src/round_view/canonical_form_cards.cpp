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
    int cards_size = cards.size();

    if (
        cards_size != 2 && // hand only
        cards_size != 2 + 3 && // hand + flop
        cards_size != 2 + 4 && // hand + flop, turn
        cards_size != 2 + 5 // hand + flop, turn, river
    ) {
        throw invalid_argument("cardsToCanonicalForm: invalid cards size");
    }

    vector<int> blocks;

    if (canonical_form_type == CanonicalFormType::STAGE_DEPENDENT) {
        if (cards_size == 2) {
            blocks = {0, 2};
        } else if (cards_size == 5) {
            blocks = {0, 2, 5};
        } else if (cards_size == 6) {
            blocks = {0, 2, 5, 6};
        } else { // if cards_size == 7
            blocks = {0, 2, 5, 6, 7};
        }
    } else if (canonical_form_type == CanonicalFormType::STAGE_INDEPENDENT) {
        if (cards_size == 2) {
            blocks = {0, 2};
        } else {
            blocks = {0, 2, cards_size};
        }
    } else {
        throw invalid_argument("Invalid canonical form type");
    }

    return cardBlocksToCanonicalFormUnsafe(cards, blocks);
}


vector<uint8_t> CanonicalFormCards::cardsToCanonicalForm_old(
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
    vector<int> full_block_starts = adjustBlockStarts(block_starts, cards.size());
    return cardBlocksToCanonicalFormUnsafe(cards, full_block_starts);
}

vector<uint8_t> CanonicalFormCards::cardBlocksToCanonicalForm_old(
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

vector<uint8_t> CanonicalFormCards::cardBlocksToCanonicalFormUnsafe(
    const vector<uint8_t>& cards,
    const vector<int> full_block_starts
) {
    // assume blocks are well-formed: [b0, b1, ..., bn] with b0=0, bn=cards.size()

    vector<int> available_relabel_idxs(24);
    for (int i = 0; i < 24; i++) { available_relabel_idxs[i] = i; }

    int n_blocks = full_block_starts.size() - 1;

    for (int block_idx = 0; block_idx < n_blocks; block_idx++) {
        int start = full_block_starts[block_idx];
        int end = full_block_starts[block_idx + 1];
        int size = end - start;
        const uint8_t* block_ptr = cards.data() + start;

        int relabel_index = available_relabel_idxs[0];
        // relabelSuitsInBlock(block_ptr, size, suit_relabels[relabel_index]);

        uint64_t best_block_id = getCardsFormId(block_ptr, size, suit_relabels[relabel_index]);
        vector<int> best_block_relabel_idxs = {relabel_index};

        for (size_t i = 1; i < available_relabel_idxs.size(); i++) {
            relabel_index = available_relabel_idxs[i];
            uint64_t relabeled_form_id = getCardsFormId(block_ptr, size, suit_relabels[relabel_index]);
            if (relabeled_form_id < best_block_id) {
                best_block_id = relabeled_form_id;
                best_block_relabel_idxs = {relabel_index};
            } else if (relabeled_form_id == best_block_id) {
                best_block_relabel_idxs.push_back(relabel_index);
            }
        }

        available_relabel_idxs = std::move(best_block_relabel_idxs);

        if (available_relabel_idxs.size() == 1) { break; }
    }

    int relabel_index = available_relabel_idxs[0];
    vector<uint8_t> cards_(cards);
    for (int block_idx = 0; block_idx < n_blocks; block_idx++) {
        int start = full_block_starts[block_idx];
        int end = full_block_starts[block_idx + 1];
        int size = end - start;
        relabelSuitsInBlock(&cards_[start], size, suit_relabels[relabel_index]);
    }
    return cards_;
}



CanonicalFormCards::RelabeledHandsAndBoard CanonicalFormCards::handsAndBoardToCanonical_old(
    const vector<Hand>& hands_in,
    const vector<uint8_t>& community_cards,
    CanonicalFormType canonical_form_type
) {
    vector<Hand> hands(hands_in.begin(), hands_in.end());

    vector<RelabeledHand> canonical_rh = relabelSuitsInHands(hands, suit_relabels[0]);

    vector<int> block_starts;
    if (canonical_form_type == CanonicalFormType::STAGE_DEPENDENT) {
        block_starts = {0, 3, 4};  // flop, turn, river
    }

    vector<uint8_t> canonical_board = relabelSuitsInBlocks(community_cards, block_starts, suit_relabels[0]);
    uint64_t smallest_form_id = getHandsAndBoardFormId(canonical_rh, canonical_board);

    for (int suit_relabel_idx = 1; suit_relabel_idx < 24; suit_relabel_idx++) {
        vector<RelabeledHand> rh = relabelSuitsInHands(hands, suit_relabels[suit_relabel_idx]);
        vector<uint8_t> board = relabelSuitsInBlocks(community_cards, block_starts, suit_relabels[suit_relabel_idx]);
        uint64_t id = getHandsAndBoardFormId(rh, board);
        if (id < smallest_form_id) {
            smallest_form_id = id;
            canonical_rh = std::move(rh);
            canonical_board = std::move(board);
        }
    }

    return RelabeledHandsAndBoard{canonical_rh, canonical_board, smallest_form_id};
}


CanonicalFormCards::RelabeledHandsAndBoard CanonicalFormCards::handsAndBoardToCanonical(
    const vector<Hand>& hands_in,
    const vector<uint8_t>& community_cards,
    CanonicalFormType canonical_form_type
) {
    uint64_t smallest_hands_form_id = getHandsFormId(hands_in, suit_relabels[0]);

    vector<int> best_hand_relabel_idxs = {0};
    for (int suit_relabel_idx = 1; suit_relabel_idx < 24; suit_relabel_idx++) {
        array<uint8_t, 4> suit_relabel = suit_relabels[suit_relabel_idx];
        uint64_t id = getHandsFormId(hands_in, suit_relabel);
        if (id < smallest_hands_form_id) {
            smallest_hands_form_id = id;
            best_hand_relabel_idxs = {suit_relabel_idx};
        } else if (id == smallest_hands_form_id) {
            best_hand_relabel_idxs.push_back(suit_relabel_idx);
        }
    }

    if (community_cards.size() == 0) {
        int relabel_idx = best_hand_relabel_idxs[0];
        vector<RelabeledHand> best_rh = relabelSuitsInHands(hands_in, suit_relabels[relabel_idx]);
        vector<uint8_t> best_board = {};
        return RelabeledHandsAndBoard{best_rh, best_board, smallest_hands_form_id};
    }

    int cc_size = community_cards.size();
    vector<int> block_starts;
    // make sure boundary indices are handled correctly
    if (canonical_form_type == CanonicalFormType::STAGE_DEPENDENT) {
        switch (cc_size) {
            case 1:
            case 2:
            case 3:
                block_starts = {0, cc_size};  // flop
                break;
            case 4:
                block_starts = {0, 3, 4};  // flop, turn
                break;
            case 5:
                block_starts = {0, 3, 4, 5};  // flop, turn, river
                break;
            default:
                throw invalid_argument("Invalid community cards size");
        }
    } else if (canonical_form_type == CanonicalFormType::STAGE_INDEPENDENT) {
        block_starts = {0, cc_size};
    } else {
        throw invalid_argument("Invalid canonical form type");
    }

    uint64_t best_board_id = getCardBlocksFormIdUnsafe(
        community_cards.data(), community_cards.size(),
        block_starts,
        suit_relabels[best_hand_relabel_idxs[0]]
    );
    int best_board_relabel_idx = best_hand_relabel_idxs[0];

    for (size_t picked_relabel_idx = 1; picked_relabel_idx < best_hand_relabel_idxs.size(); picked_relabel_idx++) {
        int relabel_idx = best_hand_relabel_idxs[picked_relabel_idx];
        array<uint8_t, 4> suit_relabel = suit_relabels[relabel_idx];

        uint64_t board_id = getCardBlocksFormIdUnsafe(
            community_cards.data(), community_cards.size(),
            block_starts,
            suit_relabel
        );
        if (board_id < best_board_id) {
            best_board_id = board_id;
            best_board_relabel_idx = relabel_idx;
        }
    }

    vector<uint8_t> best_board = relabelSuitsInBlocks(
        community_cards, block_starts, suit_relabels[best_board_relabel_idx]
    );

    vector<RelabeledHand> best_rh = relabelSuitsInHands(
        hands_in, suit_relabels[best_board_relabel_idx]
    );

    uint64_t best_form_id = 
        smallest_hands_form_id * pow52(community_cards.size()) + best_board_id;

    return RelabeledHandsAndBoard{
        best_rh,
        best_board,
        best_form_id
    };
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
        cards[i] = relabelCard(cards[i], suit_relabel);
    }

    if (size > 1 && sort) {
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

uint64_t CanonicalFormCards::getHandsFormId(const vector<Hand>& hands, const array<uint8_t, 4>& suit_relabel) {
    if (hands.empty()) {
        return 0;
    }
    // Same ordering as `getHandsFormId(relabelSuitsInHands(hands, suit_relabel))`: per-hand relabel+sort, then sort by hand_id.
    static constexpr size_t k_max_hands = 5;
    if (hands.size() > k_max_hands) {
        throw invalid_argument("getHandsFormId: hands size too large for packed id");
    }
    array<uint64_t, k_max_hands> hand_ids{};
    for (size_t i = 0; i < hands.size(); ++i) {
        hand_ids[i] = getHandFormId(hands[i], suit_relabel);
    }

    if (hands.size() == 1) {
        return hand_ids[0];
    } else if (hands.size() == 2) {
        if (hand_ids[0] < hand_ids[1]) {
            return hand_ids[0] * 52 * 52 + hand_ids[1];
        } else {
            return hand_ids[1] * 52 * 52 + hand_ids[0];
        }
    } else {
        std::sort(hand_ids.begin(), hand_ids.begin() + hands.size());
        uint64_t form_id = 0;
        for (size_t i = 0; i < hands.size(); ++i) {
            form_id *= (52 * 52);
            form_id += hand_ids[i];
        }
        return form_id;
    }
}

vector<uint8_t> CanonicalFormCards::relabelSuitsInBlocks(
    const vector<uint8_t>& cards,
    const vector<int> block_starts,
    const array<uint8_t, 4>& suit_relabel,
    bool sort
) {
    if (cards.size() == 0) { return {}; }
    
    vector<int> full_block_starts = adjustBlockStarts(block_starts, cards.size());

    vector<uint8_t> relabeled_cards(cards);
    for (size_t i = 0; i + 1 < full_block_starts.size(); i++) {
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

vector<uint8_t> CanonicalFormCards::getCardsById(uint64_t id, size_t size) {
    vector<uint8_t> cards(size);
    for (size_t i = 0; i < size; i++) {
        cards[size - 1 - i] = uint8_t(id % 52);
        id /= 52;
    }
    return cards;
}

uint64_t CanonicalFormCards::getCardsFormId(const uint8_t* cards, size_t size, const array<uint8_t, 4>& suit_relabel) {
    switch (size) {
        case 0:
            return 0;
        case 1:
            return relabelCard(cards[0], suit_relabel);
        case 2:
            return getTwoCardsFormId(cards, suit_relabel);
        case 3:
            return getThreeCardsFormId(cards, suit_relabel);
        case 4:
            return getFourCardsFormId(cards, suit_relabel);
        case 5:
            return getFiveCardsFormId(cards, suit_relabel);
        default: {
            // relabelSuitsInBlock sorts in place — need a mutable copy, 64 bit id is limited to 11 cards
            static constexpr size_t k_deck_size = 11;
            if (size > k_deck_size) {
                return 0;
            }
            array<uint8_t, k_deck_size> buf{};
            copy_n(cards, size, buf.begin());
            relabelSuitsInBlock(buf.data(), size, suit_relabel);
            return getCardsFormId(buf.data(), size);
        }
    }
}


uint64_t CanonicalFormCards::getTwoCardsFormId(const uint8_t* cards, const array<uint8_t, 4>& suit_relabel) {
    uint8_t card_0 = relabelCard(cards[0], suit_relabel);
    uint8_t card_1 = relabelCard(cards[1], suit_relabel);
    if (card_1 < card_0) {
        return card_1 * 52 + card_0; 
    } else { 
        return card_0 * 52 + card_1;
    }
}

uint64_t CanonicalFormCards::getThreeCardsFormId(const uint8_t* cards, const array<uint8_t, 4>& suit_relabel) {
    uint8_t a = relabelCard(cards[0], suit_relabel);
    uint8_t b = relabelCard(cards[1], suit_relabel);
    uint8_t c = relabelCard(cards[2], suit_relabel);

    uint8_t lo;
    uint8_t mi;
    uint8_t hi;
    if (a <= b && a <= c) {
        lo = a;
        if (b <= c) {
            mi = b;
            hi = c;
        } else {
            mi = c;
            hi = b;
        }
    } else if (b <= a && b <= c) {
        lo = b;
        if (a <= c) {
            mi = a;
            hi = c;
        } else {
            mi = c;
            hi = a;
        }
    } else {
        lo = c;
        if (a <= b) {
            mi = a;
            hi = b;
        } else {
            mi = b;
            hi = a;
        }
    }

    return lo * 52 * 52 + mi * 52 + hi;
}

uint64_t CanonicalFormCards::getFourCardsFormId(const uint8_t* cards, const array<uint8_t, 4>& suit_relabel) {
    uint8_t a = relabelCard(cards[0], suit_relabel);
    uint8_t b = relabelCard(cards[1], suit_relabel);
    uint8_t c = relabelCard(cards[2], suit_relabel);
    uint8_t d = relabelCard(cards[3], suit_relabel);
    sort4(a, b, c, d);
    return (
        a * 52 * 52 * 52 +
        b * 52 * 52 +
        c * 52 +
        d
    );
}

uint64_t CanonicalFormCards::getFiveCardsFormId(const uint8_t* cards, const array<uint8_t, 4>& suit_relabel) {
    uint8_t a = relabelCard(cards[0], suit_relabel);
    uint8_t b = relabelCard(cards[1], suit_relabel);
    uint8_t c = relabelCard(cards[2], suit_relabel);
    uint8_t d = relabelCard(cards[3], suit_relabel);
    uint8_t e = relabelCard(cards[4], suit_relabel);
    sort5(a, b, c, d, e);
    return (
        a * 52 * 52 * 52 * 52 +
        b * 52 * 52 * 52 +
        c * 52 * 52 +
        d * 52 +
        e
    );
}

uint64_t CanonicalFormCards::getHandFormId(const Hand& hand, const array<uint8_t, 4>& suit_relabel) {
    int8_t card_0 = relabelCard(hand[0], suit_relabel);
    int8_t card_1 = relabelCard(hand[1], suit_relabel);
    if (card_1 < card_0) {
        return card_1 * 52 + card_0; 
    } else { 
        return card_0 * 52 + card_1;
    }
}

uint64_t CanonicalFormCards::getCardBlocksFormId(const vector<vector<uint8_t>>& card_blocks) {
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

uint64_t CanonicalFormCards::getHandsAndBoardFormId(const vector<RelabeledHand>& hands, const vector<uint8_t>& board) {
    uint64_t form_id = 0;
    
    for (const RelabeledHand& hand : hands) {
        form_id *= (52 * 52);
        form_id += hand.hand_id;
    }
    
    for (uint8_t card : board) { 
        form_id *= 52;
        form_id += card;
    }
    return form_id;
}

vector<int> CanonicalFormCards::adjustBlockStarts(
    const vector<int> block_starts,
    size_t cards_size
) {
    vector<int> full_block_starts;

    size_t start_idx = 
    0;
    if (block_starts.size() == 0 || block_starts[0] != 0) {
        full_block_starts.push_back(0);
        start_idx = 0;
    }

    for (size_t i = start_idx; i < block_starts.size(); i++) {
        int block_start = block_starts[i];
        if (block_start > static_cast<int>(cards_size)) { break; }
        full_block_starts.push_back(block_start);
    }

    if (full_block_starts.back() != static_cast<int>(cards_size)) {
        full_block_starts.push_back(cards_size);
    }

    return full_block_starts;
}

uint64_t CanonicalFormCards::getCardBlocksFormIdUnsafe(
    const uint8_t* cards, size_t size,
    const vector<int> adjusted_blocks,
    const array<uint8_t, 4>& suit_relabel
) {
    // `adjusted_blocks` is a partition: [b0, b1, ..., bn] with b0=0, bn=total card count.
    uint64_t form_id = 0;
    for (size_t i = 0; i + 1 < adjusted_blocks.size(); ++i) {
        int start = adjusted_blocks[i];
        int end = adjusted_blocks[i + 1];
        int size = end - start;
        form_id *= pow52(size);
        form_id += getCardsFormId(cards + start, size, suit_relabel);
    }
    return form_id;
}