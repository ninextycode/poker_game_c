#include "round_view/canonical_form_cards.h"
#include <algorithm>
#include <array>
#include <stdexcept>

using namespace std;

template<typename IDType>
constexpr uint8_t CanonicalFormCardsT<IDType>::relabelCard(uint8_t card, const array<uint8_t, 4>& suit_relabel) {
    // rank stays in the high bits (card & ~3), suit (card & 3) is remapped; branchless, no div/mod
    return static_cast<uint8_t>((card & ~uint8_t(3)) + suit_relabel[card & uint8_t(3)]);
}

template<typename IDType>
void CanonicalFormCardsT<IDType>::sort2(uint8_t& x, uint8_t& y) {
    if (x > y) { std::swap(x, y); }
}

template<typename IDType>
void CanonicalFormCardsT<IDType>::sort3(uint8_t& a, uint8_t& b, uint8_t& c) {
    sort2(a, b);
    sort2(b, c);
    sort2(a, b);
}

template<typename IDType>
void CanonicalFormCardsT<IDType>::sort4(uint8_t& a, uint8_t& b, uint8_t& c, uint8_t& d) {
    sort2(a, b);
    sort2(c, d);
    sort2(a, c);
    sort2(b, d);
    sort2(b, c);
}

template<typename IDType>
void CanonicalFormCardsT<IDType>::sort5(uint8_t& a, uint8_t& b, uint8_t& c, uint8_t& d, uint8_t& e) {
    sort2(a, d);
    sort2(b, e);
    sort2(a, c);
    sort2(b, d);
    sort2(a, b);
    sort2(c, e);
    sort2(b, c);
    sort2(d, e);
    sort2(c, d);
}

template<typename IDType>
void CanonicalFormCardsT<IDType>::sortCardsInPlace(uint8_t* cards, size_t size) {
    switch (size) {
        case 0:
        case 1:
            break;
        case 2:
            sort2(cards[0], cards[1]);
            break;
        case 3:
            sort3(cards[0], cards[1], cards[2]);
            break;
        case 4:
            sort4(cards[0], cards[1], cards[2], cards[3]);
            break;
        case 5:
            sort5(cards[0], cards[1], cards[2], cards[3], cards[4]);
            break;
        default:
            std::sort(cards, cards + size);
            break;
    }
}

template<typename IDType>
IDType CanonicalFormCardsT<IDType>::pow52(size_t len) {
    constexpr auto k_pow52 = []() consteval {
        array<IDType, k_pow52_table_size> t{};
        t[0] = IDType(1);
        for (size_t i = 1; i < k_pow52_table_size; ++i) {
            t[i] = t[i - 1] * IDType(52);
        }
        return t;
    }();
    if (len < k_pow52_table_size) {
        return k_pow52[len];
    }
    IDType p = k_pow52[k_pow52_table_size - 1];
    for (size_t i = k_pow52_table_size - 1; i < len; ++i) {
        p *= IDType(52);
    }
    return p;
}

template<typename IDType>
vector<uint8_t> CanonicalFormCardsT<IDType>::cardsToCanonicalForm(
    const vector<uint8_t>& cards, CanonicalFormType canonical_form_type
) {
    int cards_size = cards.size();

    if (cards_size == 2) {  // special case for hand
        Hand canonical_hand = handToCanonicalForm(Hand(cards[0], cards[1]));
        return {canonical_hand[0], canonical_hand[1]};
    }

    if (
        cards_size != 2 && // hand only
        cards_size != 2 + 3 && // hand + flop
        cards_size != 2 + 4 && // hand + flop, turn
        cards_size != 2 + 5 // hand + flop, turn, river
    ) {
        throw invalid_argument("cardsToCanonicalForm: invalid cards size");
    }

    CanonicalBlockStarts blocks;

    if (canonical_form_type == CanonicalFormType::STAGE_DEPENDENT) {
        blocks.add(0);
        blocks.add(2);
        if (cards_size >= 5) { blocks.add(5); }
        if (cards_size >= 6) { blocks.add(6); }
        if (cards_size >= 7) { blocks.add(7); }
    } else if (canonical_form_type == CanonicalFormType::STAGE_INDEPENDENT) {
        blocks.add(0);
        blocks.add(2);
        if (cards_size != 2) { blocks.add(cards_size); }
    } else {
        throw invalid_argument("Invalid canonical form type");
    }

    return cardBlocksToCanonicalFormUnsafe(cards, blocks);
}


template<typename IDType>
vector<uint8_t> CanonicalFormCardsT<IDType>::cardsToCanonicalFormStageIndependent(
    vector<uint8_t> cards
) {
    if (cards.size() != 2 &&
        !(2 + 3 <= cards.size() && cards.size() <= 2 + 5)
    ) {
        throw invalid_argument("cardsToCanonicalFormStageIndependent: invalid cards size");
    }

    uint8_t missing_value = numeric_limits<uint8_t>::max();
    array<uint8_t, 4> suit_relabel = {
        missing_value,
        missing_value,
        missing_value,
        missing_value
    };

    // figure out the relabel defined by the hand, first 2 cards
    sort2(cards[0], cards[1]);
    uint8_t suit_0 = cards[0] % 4;
    uint8_t suit_1 = cards[1] % 4;
    bool suited_hand = suit_0 == suit_1;

    uint8_t next_suit_idx = 0;
    if (suited_hand) {
        suit_relabel[suit_0] = 0;
        next_suit_idx = 1;
    } else {
        suit_relabel[suit_0] = 0;
        suit_relabel[suit_1] = 1;
        next_suit_idx = 2;
    }

    // sorted community cards
    // sort is a bit more complicated as the cards with assigned 
    // suit_relabed should "bubble up" in the groups of cards with the same rank
    sortCardsInPlace(cards.data() + 2, cards.size() - 2);

    for (size_t i = 2; i < cards.size(); i++) {
        uint8_t suit = cards[i] % 4;
        if (suit_relabel[suit] == missing_value) {
            suit_relabel[suit] = next_suit_idx;
            next_suit_idx++;
        }
    }

    for (size_t i = 0; i < cards.size(); i++) {
        cards[i] = relabelCard(cards[i], suit_relabel);
    }
    // as "sort is more complicated", we need to sort the community cards again
    sortCardsInPlace(cards.data() + 2, cards.size() - 2);

    return cards;
}


template<typename IDType>
Hand CanonicalFormCardsT<IDType>::handToCanonicalForm(
    const Hand& hand
) {
    // faster algorithm for canonical form of hand - 2 cards:  
    // 1) swap if not in order
    // 2) relabel the first suit to zero
    // 3) relabel the second suit to one if it is different from the first

    bool same_suit = hand[0] % 4 == hand[1] % 4;

    uint8_t rank_0 = hand[0] / 4;
    uint8_t rank_1 = hand[1] / 4;
    sort2(rank_0, rank_1);

    Hand canonical_hand(
        uint8_t(rank_0 * 4),
        uint8_t(rank_1 * 4 + (same_suit ? 0 : 1))
    );

    return canonical_hand;
}

template<typename IDType>
vector<uint8_t> CanonicalFormCardsT<IDType>::cardBlocksToCanonicalForm(
    const vector<uint8_t>& cards,
    const vector<int>& block_starts
) {
    CanonicalBlockStarts full_block_starts = adjustBlockStarts(block_starts, cards.size());
    return cardBlocksToCanonicalFormUnsafe(cards, full_block_starts);
}

template<typename IDType>
vector<uint8_t> CanonicalFormCardsT<IDType>::cardBlocksToCanonicalFormUnsafe(
    const vector<uint8_t>& cards,
    const CanonicalBlockStarts& block_starts
) {
    // assume blocks are well-formed: [b0, b1, ..., bn] with b0=0, bn=cards.size()

    // Stack-only candidate sets (at most 24 suit relabels) keep this allocation-free.
    array<uint8_t, 24> available_relabel_idxs{};
    int n_available_relabel_idxs = 24;
    for (uint8_t i = 0; i < 24; i++) {
        available_relabel_idxs[i] = i;
    }

    int n_blocks = block_starts.size() - 1;

    for (int block_idx = 0; block_idx < n_blocks; block_idx++) {
        int start = block_starts[block_idx];
        int end = block_starts[block_idx + 1];
        int size = end - start;
        const uint8_t* block_ptr = cards.data() + start;

        IDType best_block_id = getCardsFormIdLookup(block_ptr, size, relabel_lookup[available_relabel_idxs[0]]);
        array<uint8_t, 24> best{};
        int n_best = 0;
        best[n_best++] = available_relabel_idxs[0];

        for (int i = 1; i < n_available_relabel_idxs; i++) {
            uint8_t relabel_index = available_relabel_idxs[i];
            IDType relabeled_form_id = getCardsFormIdLookup(block_ptr, size, relabel_lookup[relabel_index]);
            if (relabeled_form_id < best_block_id) {
                best_block_id = relabeled_form_id;
                n_best = 0;
                best[n_best++] = relabel_index;
            } else if (relabeled_form_id == best_block_id) {
                best[n_best++] = relabel_index;
            }
        }

        available_relabel_idxs = best;
        n_available_relabel_idxs = n_best;

        if (n_available_relabel_idxs == 1) { break; }
    }

    uint8_t relabel_index = available_relabel_idxs[0];
    const array<uint8_t, 52>& relabel_row = relabel_lookup[relabel_index];
    vector<uint8_t> cards_(cards);
    for (int block_idx = 0; block_idx < n_blocks; block_idx++) {
        int start = block_starts[block_idx];
        int end = block_starts[block_idx + 1];
        int size = end - start;
        relabelSuitsInBlock(&cards_[start], size, relabel_row);
    }
    return cards_;
}



template<typename IDType>
typename CanonicalFormCardsT<IDType>::RelabeledHandsAndBoard
CanonicalFormCardsT<IDType>::handsAndBoardToCanonical(
    const vector<Hand>& hands_in,
    const vector<uint8_t>& community_cards,
    CanonicalFormType canonical_form_type
) {
    // Hand phase: minimize the packed hands key over all 24 suit relabels, keeping every
    // relabel tied for the minimum. Stack-only (no heap) so the hot path stays allocation-free.
    IDType smallest_hands_form_id = getHandsFormIdLookup(hands_in, relabel_lookup[0]);
    array<uint8_t, 24> tied_relabels{};
    int n_tied = 0;
    tied_relabels[n_tied++] = 0;
    for (uint8_t relabel_idx = 1; relabel_idx < 24; relabel_idx++) {
        IDType id = getHandsFormIdLookup(hands_in, relabel_lookup[relabel_idx]);
        if (id < smallest_hands_form_id) {
            smallest_hands_form_id = id;
            n_tied = 0;
            tied_relabels[n_tied++] = relabel_idx;
        } else if (id == smallest_hands_form_id) {
            tied_relabels[n_tied++] = relabel_idx;
        }
    }

    if (community_cards.size() == 0) {
        vector<RelabeledHand> best_rh =
            relabelSuitsInHands(hands_in, relabel_lookup[tied_relabels[0]]);
        return RelabeledHandsAndBoard{best_rh, {}, smallest_hands_form_id};
    }

    const int cc_size = static_cast<int>(community_cards.size());

    // Stage-independent: the board is a single block. Board search + materialization run
    // with no heap allocation beyond the two returned vectors.
    if (canonical_form_type == CanonicalFormType::STAGE_INDEPENDENT) {
        int best_idx = tied_relabels[0];
        IDType best_board_id =
            getCardsFormIdLookup(community_cards.data(), cc_size, relabel_lookup[best_idx]);
        for (int t = 1; t < n_tied; t++) {
            int relabel_idx = tied_relabels[t];
            IDType board_id =
                getCardsFormIdLookup(community_cards.data(), cc_size, relabel_lookup[relabel_idx]);
            if (board_id < best_board_id) {
                best_board_id = board_id;
                best_idx = relabel_idx;
            }
        }

        vector<uint8_t> best_board(community_cards);
        relabelSuitsInBlock(best_board.data(), best_board.size(), relabel_lookup[best_idx]);
        vector<RelabeledHand> best_rh = relabelSuitsInHands(hands_in, relabel_lookup[best_idx]);
        IDType best_form_id = smallest_hands_form_id * pow52(cc_size) + best_board_id;
        return RelabeledHandsAndBoard{best_rh, best_board, best_form_id};
    }

    if (canonical_form_type != CanonicalFormType::STAGE_DEPENDENT) {
        throw invalid_argument("Invalid canonical form type");
    }

    // Stage-dependent: board split into flop / turn / river blocks.
    CanonicalBlockStarts block_starts;
    switch (cc_size) {
        case 1:
        case 2:
        case 3:
            block_starts.add(0);
            block_starts.add(cc_size);  // flop
            break;
        case 4:
            block_starts.add(0);
            block_starts.add(3);
            block_starts.add(4);  // flop, turn
            break;
        case 5:
            block_starts.add(0);
            block_starts.add(3);
            block_starts.add(4);
            block_starts.add(5);  // flop, turn, river
            break;
        default:
            throw invalid_argument("Invalid community cards size");
    }

    int best_board_relabel_idx = tied_relabels[0];
    IDType best_board_id = getCardBlocksFormIdLookup(
        community_cards.data(),
        block_starts,
        relabel_lookup[best_board_relabel_idx]
    );
    for (int t = 1; t < n_tied; t++) {
        int relabel_idx = tied_relabels[t];
        IDType board_id = getCardBlocksFormIdLookup(
            community_cards.data(),
            block_starts,
            relabel_lookup[relabel_idx]
        );
        if (board_id < best_board_id) {
            best_board_id = board_id;
            best_board_relabel_idx = relabel_idx;
        }
    }

    vector<uint8_t> best_board = relabelSuitsInBlocks(
        community_cards, block_starts, relabel_lookup[best_board_relabel_idx]
    );
    vector<RelabeledHand> best_rh = relabelSuitsInHands(
        hands_in, relabel_lookup[best_board_relabel_idx]
    );
    IDType best_form_id =
        smallest_hands_form_id * pow52(community_cards.size()) + best_board_id;

    return RelabeledHandsAndBoard{best_rh, best_board, best_form_id};
}



template<typename IDType>
bool CanonicalFormCardsT<IDType>::isCanonicalHandsAndBoard(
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

template<typename IDType>
bool CanonicalFormCardsT<IDType>::isCanonicalHandsAndBoard(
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

template<typename IDType>
vector<uint8_t> CanonicalFormCardsT<IDType>::relabelSuitsHandBoard(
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
        sort2(relabeled_cards[0], relabeled_cards[1]);
    }

    if (canonical_form_type == CanonicalFormType::STAGE_DEPENDENT) {
        // sort first 3 community cards - flop
        if (relabeled_cards.size() >= 5) {
            sort3(relabeled_cards[2], relabeled_cards[3], relabeled_cards[4]);
        }
    } else if (canonical_form_type == CanonicalFormType::STAGE_INDEPENDENT) {
        // sort all community cards
        if (relabeled_cards.size() > 2) {
            sortCardsInPlace(relabeled_cards.data() + 2, relabeled_cards.size() - 2);
        }
    } else {
        throw invalid_argument("Invalid canonical form type");
    }
    return relabeled_cards;
}


template<typename IDType>
void CanonicalFormCardsT<IDType>::relabelSuitsInBlock(
    uint8_t* cards, size_t size, 
    const array<uint8_t, 4>& suit_relabel,
    bool sort
) {
    for (size_t i = 0; i < size; i++) {
        cards[i] = relabelCard(cards[i], suit_relabel);
    }

    if (size > 1 && sort) {
        sortCardsInPlace(cards, size);
    }
}

template<typename IDType>
void CanonicalFormCardsT<IDType>::relabelSuitsInBlock(
    uint8_t* cards, size_t size,
    const array<uint8_t, 52>& relabel_row,
    bool sort
) {
    for (size_t i = 0; i < size; i++) {
        cards[i] = relabel_row[cards[i]];
    }

    if (size > 1 && sort) {
        sortCardsInPlace(cards, size);
    }
}


template<typename IDType>
vector<typename CanonicalFormCardsT<IDType>::RelabeledHand>
CanonicalFormCardsT<IDType>::relabelSuitsInHands(
    const vector<Hand>& hands,
    const array<uint8_t, 4>& suit_relabel
) {
    vector<RelabeledHand> relabeled;
    relabeled.reserve(hands.size());
    for (size_t i = 0; i < hands.size(); i++) {
        uint8_t card_0 = relabelCard(hands[i][0], suit_relabel);
        uint8_t card_1 = relabelCard(hands[i][1], suit_relabel);
        sort2(card_0, card_1);
        Hand h = {card_0, card_1};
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

template<typename IDType>
vector<typename CanonicalFormCardsT<IDType>::RelabeledHand>
CanonicalFormCardsT<IDType>::relabelSuitsInHands(
    const vector<Hand>& hands,
    const array<uint8_t, 52>& relabel_row
) {
    vector<RelabeledHand> relabeled;
    relabeled.reserve(hands.size());
    for (size_t i = 0; i < hands.size(); i++) {
        uint8_t card_0 = relabel_row[hands[i][0]];
        uint8_t card_1 = relabel_row[hands[i][1]];
        sort2(card_0, card_1);
        Hand h = {card_0, card_1};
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

template<typename IDType>
IDType CanonicalFormCardsT<IDType>::getHandsFormId(const vector<RelabeledHand>& relabeled_hands) {
    IDType form_id = 0;
    for (const RelabeledHand& hand : relabeled_hands) {
        form_id *= (52 * 52);
        form_id += hand.hand_id;
    }
    return form_id;
}

template<typename IDType>
IDType CanonicalFormCardsT<IDType>::getHandsFormId(const vector<Hand>& hands, const array<uint8_t, 4>& suit_relabel) {
    if (hands.empty()) {
        return 0;
    }
    // Same ordering as `getHandsFormId(relabelSuitsInHands(hands, suit_relabel))`: per-hand relabel+sort, then sort by hand_id.
    static constexpr size_t k_max_hands = 5;
    if (hands.size() > k_max_hands) {
        throw invalid_argument("getHandsFormId: hands size too large for packed id");
    }
    array<IDType, k_max_hands> hand_ids{};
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
        IDType form_id = 0;
        for (size_t i = 0; i < hands.size(); ++i) {
            form_id *= (52 * 52);
            form_id += hand_ids[i];
        }
        return form_id;
    }
}

template<typename IDType>
vector<uint8_t> CanonicalFormCardsT<IDType>::relabelSuitsInBlocks(
    const vector<uint8_t>& cards,
    const CanonicalBlockStarts& block_starts,
    const array<uint8_t, 4>& suit_relabel,
    bool sort
) {
    if (cards.size() == 0) { return {}; }

    vector<uint8_t> relabeled_cards(cards);
    for (int i = 0; i + 1 < block_starts.size(); i++) {
        int start = block_starts[i];
        int end = block_starts[i + 1];
        relabelSuitsInBlock(relabeled_cards.data() + start, end - start, suit_relabel, sort);
    }

    return relabeled_cards;
}

template<typename IDType>
vector<uint8_t> CanonicalFormCardsT<IDType>::relabelSuitsInBlocks(
    const vector<uint8_t>& cards,
    const CanonicalBlockStarts& block_starts,
    const array<uint8_t, 52>& relabel_row,
    bool sort
) {
    if (cards.size() == 0) { return {}; }

    vector<uint8_t> relabeled_cards(cards);
    for (int i = 0; i + 1 < block_starts.size(); i++) {
        int start = block_starts[i];
        int end = block_starts[i + 1];
        relabelSuitsInBlock(relabeled_cards.data() + start, end - start, relabel_row, sort);
    }

    return relabeled_cards;
}

template<typename IDType>
IDType CanonicalFormCardsT<IDType>::getCardsFormId(const uint8_t* cards, size_t size) {
    IDType form_id = 0;
    for (size_t i = 0; i < size; i++) {
        form_id *= 52;
        form_id += IDType(cards[i]);
    }
    return form_id;
}

template<typename IDType>
IDType CanonicalFormCardsT<IDType>::getCardsFormId(const vector<uint8_t>& cards) {
    return getCardsFormId(cards.data(), cards.size());
}

template<typename IDType>
IDType CanonicalFormCardsT<IDType>::getCardsFormId(const Hand& hand) {
    return getCardsFormId(hand.data(), 2);
}

template<typename IDType>
vector<uint8_t> CanonicalFormCardsT<IDType>::getCardsById(IDType id, size_t size) {
    vector<uint8_t> cards(size);
    for (size_t i = 0; i < size; i++) {
        cards[size - 1 - i] = uint8_t(id % 52);
        id /= 52;
    }
    return cards;
}

template<typename IDType>
IDType CanonicalFormCardsT<IDType>::getCardsFormId(const uint8_t* cards, size_t size, const array<uint8_t, 4>& suit_relabel) {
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
            // relabelSuitsInBlock sorts in place — need a mutable copy
            if (size > k_max_packed_cards) {
                throw invalid_argument("getCardsFormId: size too large for packed id");
            }
            array<uint8_t, k_max_packed_cards> buf{};
            copy_n(cards, size, buf.begin());
            relabelSuitsInBlock(buf.data(), size, suit_relabel);
            return getCardsFormId(buf.data(), size);
        }
    }
}


template<typename IDType>
IDType CanonicalFormCardsT<IDType>::getTwoCardsFormId(const uint8_t* cards, const array<uint8_t, 4>& suit_relabel) {
    uint8_t card_0 = relabelCard(cards[0], suit_relabel);
    uint8_t card_1 = relabelCard(cards[1], suit_relabel);
    sort2(card_0, card_1);
    return card_0 * 52 + card_1;
}

template<typename IDType>
IDType CanonicalFormCardsT<IDType>::getThreeCardsFormId(const uint8_t* cards, const array<uint8_t, 4>& suit_relabel) {
    uint8_t a = relabelCard(cards[0], suit_relabel);
    uint8_t b = relabelCard(cards[1], suit_relabel);
    uint8_t c = relabelCard(cards[2], suit_relabel);
    sort3(a, b, c);
    return a * 52 * 52 + b * 52 + c;
}

template<typename IDType>
IDType CanonicalFormCardsT<IDType>::getFourCardsFormId(const uint8_t* cards, const array<uint8_t, 4>& suit_relabel) {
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

template<typename IDType>
IDType CanonicalFormCardsT<IDType>::getFiveCardsFormId(const uint8_t* cards, const array<uint8_t, 4>& suit_relabel) {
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

template<typename IDType>
IDType CanonicalFormCardsT<IDType>::getHandFormId(const Hand& hand, const array<uint8_t, 4>& suit_relabel) {
    uint8_t card_0 = relabelCard(hand[0], suit_relabel);
    uint8_t card_1 = relabelCard(hand[1], suit_relabel);
    sort2(card_0, card_1);
    return card_0 * 52 + card_1;
}

template<typename IDType>
IDType CanonicalFormCardsT<IDType>::getCardBlocksFormId(const vector<vector<uint8_t>>& card_blocks) {
    IDType form_id = 0;
    for (const vector<uint8_t>& card_block : card_blocks) {
        form_id *= 52;
        form_id += getCardsFormId(card_block.data(), card_block.size());
    }
    return form_id;
}

template<typename IDType>
IDType CanonicalFormCardsT<IDType>::getHandsFormId(const vector<Hand>& hands) {
    IDType form_id = 0;
    for (const Hand& hand : hands) {
        IDType hand_id = getCardsFormId(hand.data(), 2);
        form_id *= (52 * 52);
        form_id += hand_id;
    }
    return form_id;
}

template<typename IDType>
IDType CanonicalFormCardsT<IDType>::getHandsAndBoardFormId(const vector<RelabeledHand>& hands, const vector<uint8_t>& board) {
    IDType form_id = 0;
    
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

template<typename IDType>
typename CanonicalFormCardsT<IDType>::CanonicalBlockStarts
CanonicalFormCardsT<IDType>::adjustBlockStarts(
    const vector<int>& block_starts,
    size_t cards_size
) {
    CanonicalBlockStarts full_block_starts;

    if (block_starts.size() == 0 || block_starts[0] != 0) {
        full_block_starts.add(0);
    }

    for (size_t i = 0; i < block_starts.size(); i++) {
        int block_start = block_starts[i];
        if (block_start > static_cast<int>(cards_size)) { break; }
        full_block_starts.add(block_start);
    }

    if (full_block_starts.back() != static_cast<int>(cards_size)) {
        full_block_starts.add(cards_size);
    }

    return full_block_starts;
}

template<typename IDType>
IDType CanonicalFormCardsT<IDType>::getCardsFormIdLookup(
    const uint8_t* cards, size_t size, const array<uint8_t, 52>& relabel_row
) {
    // Relabel via the lookup row into a scratch buffer, sort, then base-52 pack. Output matches
    // getCardsFormId(cards, size, suit_relabel) for the equivalent 4-entry relabel.
    if (size > k_max_packed_cards) {
        throw invalid_argument("getCardsFormIdLookup: size too large for packed id");
    }
    array<uint8_t, k_max_packed_cards> buf{};
    for (size_t i = 0; i < size; ++i) {
        buf[i] = relabel_row[cards[i]];
    }
    sortCardsInPlace(buf.data(), size);
    return getCardsFormId(buf.data(), size);
}

template<typename IDType>
IDType CanonicalFormCardsT<IDType>::getHandsFormIdLookup(
    const vector<Hand>& hands, const array<uint8_t, 52>& relabel_row
) {
    // Mirrors getHandsFormId(hands, suit_relabel): per-hand relabel+sort, then sort by hand id.
    if (hands.empty()) {
        return 0;
    }
    static constexpr size_t k_max_hands = 5;
    if (hands.size() > k_max_hands) {
        throw invalid_argument("getHandsFormIdLookup: hands size too large for packed id");
    }
    array<IDType, k_max_hands> hand_ids{};
    for (size_t i = 0; i < hands.size(); ++i) {
        uint8_t card_0 = relabel_row[hands[i][0]];
        uint8_t card_1 = relabel_row[hands[i][1]];
        sort2(card_0, card_1);
        hand_ids[i] = IDType(card_0) * 52 + card_1;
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
        IDType form_id = 0;
        for (size_t i = 0; i < hands.size(); ++i) {
            form_id *= (52 * 52);
            form_id += hand_ids[i];
        }
        return form_id;
    }
}

template<typename IDType>
IDType CanonicalFormCardsT<IDType>::getCardBlocksFormIdLookup(
    const uint8_t* cards,
    const CanonicalBlockStarts& adjusted_blocks,
    const array<uint8_t, 52>& relabel_row
) {
    // `adjusted_blocks` is a partition: [b0, b1, ..., bn] with b0=0, bn=total card count.
    IDType form_id = 0;
    for (int i = 0; i + 1 < adjusted_blocks.size(); ++i) {
        int start = adjusted_blocks[i];
        int end = adjusted_blocks[i + 1];
        int block_size = end - start;
        form_id *= pow52(block_size);
        form_id += getCardsFormIdLookup(cards + start, block_size, relabel_row);
    }
    return form_id;
}

// Explicit instantiations: default uint64_t key and a wide 128-bit key (perf comparison).
template class CanonicalFormCardsT<uint64_t>;
template class CanonicalFormCardsT<unsigned __int128>;
