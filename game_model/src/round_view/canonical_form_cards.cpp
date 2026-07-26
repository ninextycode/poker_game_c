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
HandAndCommunityCards CanonicalFormCardsT<IDType>::cardsToCanonicalForm(
    span<const uint8_t> cards, CanonicalFormType canonical_form_type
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

    if (canonical_form_type == CanonicalFormType::STAGE_INDEPENDENT) {
        return cardsToCanonicalFormStageIndependent(cards);
    }
    else {
        return cardsToCanonicalFormStageDependent(cards);
    }
}

template<typename IDType>
HandAndCommunityCards CanonicalFormCardsT<IDType>::cardsToCanonicalFormGenericBlockLoop(
    span<const uint8_t> cards, CanonicalFormType canonical_form_type
) {
    int cards_size = cards.size();

    if (
        cards_size != 2 &&
        cards_size != 2 + 3 &&
        cards_size != 2 + 4 &&
        cards_size != 2 + 5
    ) {
        throw invalid_argument("cardsToCanonicalFormViaBlockLoop: invalid cards size");
    }

    if (cards_size == 2) {
        Hand canonical_hand = handToCanonicalForm(Hand(cards[0], cards[1]));
        HandAndCommunityCards out(2);
        out.data()[0] = canonical_hand[0];
        out.data()[1] = canonical_hand[1];
        return out;
    }

    return cardBlocksToCanonicalForm(
        cards,
        getBlocksForSizeAndType(cards.size(), canonical_form_type)
    );
}

template<typename IDType>
HandAndCommunityCards CanonicalFormCardsT<IDType>::cardsToCanonicalFormStageIndependent(
    span<const uint8_t> cards
) {
    if (cards.size() != 2 &&
        !(2 + 3 <= cards.size() && cards.size() <= 2 + 5)
    ) {
        throw invalid_argument("cardsToCanonicalFormStageIndependent: invalid cards size");
    }

    if (cards.size() == 2) {
        Hand canonical_hand = handToCanonicalForm(Hand(cards[0], cards[1]));
        HandAndCommunityCards out(2);
        out.data()[0] = canonical_hand[0];
        out.data()[1] = canonical_hand[1];
        return out;
    }

    // Unrolled stage-independent blocks [0, 2, n]: minimize hand id, then board id
    // among tied hand relabels. Matches cardBlocksToCanonicalForm semantics without
    // the generic block-loop overhead.
    const uint8_t* hand_ptr = cards.data();
    const uint8_t* board_ptr = cards.data() + 2;
    const size_t board_size = cards.size() - 2;

    IDType best_hand_id = getCardsFormIdThroughLookup(hand_ptr, 2, relabel_lookup[0]);
    array<uint8_t, 24> tied_relabels{};
    int n_tied = 0;
    tied_relabels[n_tied++] = 0;

    for (uint8_t relabel_idx = 1; relabel_idx < 24; relabel_idx++) {
        IDType hand_id = getCardsFormIdThroughLookup(
            hand_ptr, 2, relabel_lookup[relabel_idx]
        );
        if (hand_id < best_hand_id) {
            best_hand_id = hand_id;
            n_tied = 0;
            tied_relabels[n_tied++] = relabel_idx;
        } else if (hand_id == best_hand_id) {
            tied_relabels[n_tied++] = relabel_idx;
        }
    }

    uint8_t best_relabel_idx = tied_relabels[0];
    IDType best_board_id = getCardsFormIdThroughLookup(
        board_ptr, board_size, relabel_lookup[best_relabel_idx]
    );
    for (int t = 1; t < n_tied; t++) {
        uint8_t relabel_idx = tied_relabels[t];
        IDType board_id = getCardsFormIdThroughLookup(
            board_ptr, board_size, relabel_lookup[relabel_idx]
        );
        if (board_id < best_board_id) {
            best_board_id = board_id;
            best_relabel_idx = relabel_idx;
        }
    }

    HandAndCommunityCards out(cards);
    uint8_t* out_data = out.data();
    const array<uint8_t, 52>& relabel_row = relabel_lookup[best_relabel_idx];
    relabelSuitsInBlock(out_data, 2, relabel_row, true);
    relabelSuitsInBlock(out_data + 2, board_size, relabel_row, true);
    return out;
}

template<typename IDType>
HandAndCommunityCards CanonicalFormCardsT<IDType>::cardsToCanonicalFormStageDependent(
    span<const uint8_t> cards
) {
    if (cards.size() != 2 &&
        !(2 + 3 <= cards.size() && cards.size() <= 2 + 5)
    ) {
        throw invalid_argument("cardsToCanonicalFormStageDependent: invalid cards size");
    }

    if (cards.size() == 2) {
        Hand canonical_hand = handToCanonicalForm(Hand(cards[0], cards[1]));
        HandAndCommunityCards out(2);
        out.data()[0] = canonical_hand[0];
        out.data()[1] = canonical_hand[1];
        return out;
    }

    // Flop-only layout [0, 2, 5] matches stage-independent blocks.
    if (cards.size() == 5) {
        return cardsToCanonicalFormStageIndependent(cards);
    }

    // Fixed stage-dependent blocks [0, 2, 5, 6] or [0, 2, 5, 6, 7].
    array<uint8_t, 24> tied_relabels{};
    int n_tied = 24;
    for (uint8_t i = 0; i < 24; i++) {
        tied_relabels[i] = i;
    }

    n_tied = pickBestAmongTiedRelabelsForBlock(cards.data(), 2, tied_relabels, n_tied);
    n_tied = pickBestAmongTiedRelabelsForBlock(cards.data() + 2, 3, tied_relabels, n_tied);

    if (cards.size() >= 6) {
        n_tied = pickBestAmongTiedRelabelsForBlock(cards.data() + 5, 1, tied_relabels, n_tied);
    }
    if (cards.size() >= 7) {
        n_tied = pickBestAmongTiedRelabelsForBlock(cards.data() + 6, 1, tied_relabels, n_tied);
    }

    HandAndCommunityCards out(cards);
    uint8_t* out_data = out.data();
    const array<uint8_t, 52>& relabel_row = relabel_lookup[tied_relabels[0]];
    relabelSuitsInBlock(out_data, 2, relabel_row, true);
    relabelSuitsInBlock(out_data + 2, 3, relabel_row, true);
    if (cards.size() >= 6) {
        relabelSuitsInBlock(out_data + 5, 1, relabel_row, true);
    }
    if (cards.size() >= 7) {
        relabelSuitsInBlock(out_data + 6, 1, relabel_row, true);
    }
    return out;
}

template<typename IDType>
int CanonicalFormCardsT<IDType>::pickBestAmongTiedRelabelsForBlock(
    const uint8_t* block_ptr,
    size_t block_size,
    array<uint8_t, 24>& tied,
    int n_tied
) {
    IDType best_block_id = getCardsFormIdThroughLookup(
        block_ptr, block_size, relabel_lookup[tied[0]]
    );
    array<uint8_t, 24> best{};
    int n_best = 0;
    best[n_best++] = tied[0];

    for (int i = 1; i < n_tied; i++) {
        uint8_t relabel_index = tied[i];
        IDType relabeled_form_id = getCardsFormIdThroughLookup(
            block_ptr, block_size, relabel_lookup[relabel_index]
        );
        if (relabeled_form_id < best_block_id) {
            best_block_id = relabeled_form_id;
            n_best = 0;
            best[n_best++] = relabel_index;
        } else if (relabeled_form_id == best_block_id) {
            best[n_best++] = relabel_index;
        }
    }

    for (int i = 0; i < n_best; i++) {
        tied[i] = best[i];
    }
    return n_best;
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
typename CanonicalFormCardsT<IDType>::CanonicalBlocks
CanonicalFormCardsT<IDType>::getBlocksForSizeAndType(
    size_t cards_size,
    CanonicalFormType canonical_form_type,
    bool with_hand_block
) {
    size_t offset = with_hand_block ? 2 : 0;
    size_t board_size = cards_size - offset;

    if (board_size != 0 && board_size != 3 && board_size != 4 && board_size != 5) {
        throw invalid_argument("getBlocksForSizeAndType: invalid board size");
    }

    CanonicalBlocks blocks;
    blocks.add(0);
    if (with_hand_block) {
        blocks.add(2);
    }

    if (canonical_form_type == CanonicalFormType::STAGE_INDEPENDENT) {
        if (!(with_hand_block && cards_size == 2)) {
            blocks.add(cards_size);
        }
        return blocks;
    }

    // One boundary per completed street: flop (3), turn (4), river (5).
    for (size_t street = 3; street <= std::min<size_t>(board_size, 5); ++street) {
        blocks.add(offset + street);
    }
    return blocks;
}

template<typename IDType>
HandAndCommunityCards CanonicalFormCardsT<IDType>::cardBlocksToCanonicalForm(
    span<const uint8_t> cards,
    const CanonicalBlocks& blocks
) {
    // assume blocks are well-formed: [b0, b1, ..., bn] with b0=0, bn=cards.size()

    // Stack-only candidate sets (at most 24 suit relabels) keep this allocation-free.
    array<uint8_t, 24> available_relabel_idxs{};
    int n_available_relabel_idxs = 24;
    for (uint8_t i = 0; i < 24; i++) {
        available_relabel_idxs[i] = i;
    }

    int n_blocks = blocks.size() - 1;

    for (int block_idx = 0; block_idx < n_blocks; block_idx++) {
        int start = blocks[block_idx];
        int end = blocks[block_idx + 1];
        int size = end - start;
        const uint8_t* block_ptr = cards.data() + start;

        IDType best_block_id = getCardsFormIdThroughLookup(block_ptr, size, relabel_lookup[available_relabel_idxs[0]]);
        array<uint8_t, 24> best{};
        int n_best = 0;
        best[n_best++] = available_relabel_idxs[0];

        for (int i = 1; i < n_available_relabel_idxs; i++) {
            uint8_t relabel_index = available_relabel_idxs[i];
            IDType relabeled_form_id = getCardsFormIdThroughLookup(block_ptr, size, relabel_lookup[relabel_index]);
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
    HandAndCommunityCards out(cards);
    relabelSuitsInBlocks(
        out.span(),
        blocks,
        relabel_row
    );
    return out;
}



template<typename IDType>
typename CanonicalFormCardsT<IDType>::RelabeledHandsAndBoard
CanonicalFormCardsT<IDType>::handsAndBoardToCanonical(
    span<const Hand> hands_in,
    span<const uint8_t> community_cards,
    CanonicalFormType canonical_form_type
) {
    // Hand phase: minimize the packed hands key over all 24 suit relabels, keeping every
    // relabel tied for the minimum. Stack-only (no heap) so the hot path stays allocation-free.
    IDType smallest_hands_form_id = getHandsFormIdThroughLookup(hands_in, relabel_lookup[0]);
    array<uint8_t, 24> tied_relabels{};
    int n_tied = 0;
    tied_relabels[n_tied++] = 0;
    for (uint8_t relabel_idx = 1; relabel_idx < 24; relabel_idx++) {
        IDType id = getHandsFormIdThroughLookup(hands_in, relabel_lookup[relabel_idx]);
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
            relabelSuitsInHandsThroughLookup(hands_in, relabel_lookup[tied_relabels[0]]);
        return RelabeledHandsAndBoard{best_rh, CommunityCards{}, smallest_hands_form_id};
    }

    const int cc_size = static_cast<int>(community_cards.size());

    // Stage-independent: the board is a single block. Board search + materialization run
    // with no heap allocation beyond the two returned vectors.
    if (canonical_form_type == CanonicalFormType::STAGE_INDEPENDENT) {
        int best_idx = tied_relabels[0];
        IDType best_board_id =
            getCardsFormIdThroughLookup(community_cards.data(), cc_size, relabel_lookup[best_idx]);
        for (int t = 1; t < n_tied; t++) {
            int relabel_idx = tied_relabels[t];
            IDType board_id =
                getCardsFormIdThroughLookup(community_cards.data(), cc_size, relabel_lookup[relabel_idx]);
            if (board_id < best_board_id) {
                best_board_id = board_id;
                best_idx = relabel_idx;
            }
        }

        CommunityCards best_board(community_cards);
        relabelSuitsInBlock(best_board.data(), best_board.size(), relabel_lookup[best_idx]);
        vector<RelabeledHand> best_rh = relabelSuitsInHandsThroughLookup(hands_in, relabel_lookup[best_idx]);
        IDType best_form_id = smallest_hands_form_id * pow52(cc_size) + best_board_id;
        return RelabeledHandsAndBoard{best_rh, best_board, best_form_id};
    }

    if (canonical_form_type != CanonicalFormType::STAGE_DEPENDENT) {
        throw invalid_argument("Invalid canonical form type");
    }

    // Stage-dependent: board split into flop / turn / river blocks.
    CanonicalBlocks blocks = getBlocksForSizeAndType(
        community_cards.size(),
        canonical_form_type,
        false
    );

    int best_board_relabel_idx = tied_relabels[0];
    IDType best_board_id = getBlocksFormIdThroughLookup(
        community_cards,
        blocks,
        relabel_lookup[best_board_relabel_idx]
    );
    for (int t = 1; t < n_tied; t++) {
        int relabel_idx = tied_relabels[t];
        IDType board_id = getBlocksFormIdThroughLookup(
            community_cards,
            blocks,
            relabel_lookup[relabel_idx]
        );
        if (board_id < best_board_id) {
            best_board_id = board_id;
            best_board_relabel_idx = relabel_idx;
        }
    }

    CommunityCards best_board(community_cards);
    relabelSuitsInBlocks(best_board.span(), blocks, relabel_lookup[best_board_relabel_idx]);
    vector<RelabeledHand> best_rh = relabelSuitsInHandsThroughLookup(
        hands_in, relabel_lookup[best_board_relabel_idx]
    );
    IDType best_form_id =
        smallest_hands_form_id * pow52(community_cards.size()) + best_board_id;

    return RelabeledHandsAndBoard{best_rh, best_board, best_form_id};
}

template<typename IDType>
bool CanonicalFormCardsT<IDType>::isCanonicalHandsAndBoard(
    const RelabeledHandsAndBoard& canon,
    span<const Hand> hands,
    span<const uint8_t> community_cards
) {
    if (canon.community_cards.size() != community_cards.size()) {
        return false;
    }
    for (size_t i = 0; i < community_cards.size(); ++i) {
        if (canon.community_cards[i] != community_cards[i]) {
            return false;
        }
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
    span<const Hand> hands,
    span<const uint8_t> community_cards,
    CanonicalFormType canonical_form_type
) {
    return isCanonicalHandsAndBoard(
        handsAndBoardToCanonical(hands, community_cards, canonical_form_type),
        hands,
        community_cards
    );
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
CanonicalFormCardsT<IDType>::relabelSuitsInHandsThroughLookup(
    span<const Hand> hands,
    const array<uint8_t, 52>& relabel_row
) {
    vector<RelabeledHand> relabeled;
    relabeled.reserve(hands.size());
    for (size_t i = 0; i < hands.size(); i++) {
        uint8_t card_0 = relabel_row[hands[i][0]];
        uint8_t card_1 = relabel_row[hands[i][1]];
        sort2(card_0, card_1);
        Hand h = {card_0, card_1};
        relabeled.push_back({h, int(i)});
    }
    std::sort(relabeled.begin(), relabeled.end(), [](const RelabeledHand& a, const RelabeledHand& b) {
        return a.hand < b.hand;
    });
    return relabeled;
}

template<typename IDType>
void CanonicalFormCardsT<IDType>::relabelSuitsInBlocks(
    span<uint8_t> cards,
    const CanonicalBlocks& blocks,
    const array<uint8_t, 52>& relabel_row,
    bool sort
) {
    // assume blocks are well-formed: [b0, b1, ..., bn] with b0=0, bn=cards.size()
    for (size_t i = 0; (i + 1) < blocks.size(); i++) {
        size_t start = blocks[i];
        size_t end = blocks[i + 1];
        relabelSuitsInBlock(
            cards.data() + start,
            end - start,
            relabel_row,
            sort
        );
    }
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
IDType CanonicalFormCardsT<IDType>::getHandsAndBoardFormId(
    span<const RelabeledHand> hands,
    span<const uint8_t> board
) {
    IDType form_id = 0;

    for (const RelabeledHand& hand : hands) {
        form_id *= (52 * 52);
        form_id += getCardsFormId(hand.hand);
    }

    for (uint8_t card : board) {
        form_id *= 52;
        form_id += card;
    }
    return form_id;
}

template<typename IDType>
IDType CanonicalFormCardsT<IDType>::getCardsFormIdThroughLookup(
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
IDType CanonicalFormCardsT<IDType>::getHandsFormIdThroughLookup(
    span<const Hand> hands, const array<uint8_t, 52>& relabel_row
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
IDType CanonicalFormCardsT<IDType>::getBlocksFormIdThroughLookup(
    span<const uint8_t> cards,
    const CanonicalBlocks& blocks,
    const array<uint8_t, 52>& relabel_row
) {
    // `adjusted_blocks` is a partition: [b0, b1, ..., bn] with b0=0, bn=total card count.
    IDType form_id = 0;
    for (size_t i = 0; i + 1 < blocks.size(); ++i) {
        size_t start = blocks[i];
        size_t end = blocks[i + 1];
        size_t block_size = end - start;
        form_id *= pow52(block_size);
        form_id += getCardsFormIdThroughLookup(
            cards.data() + start,
            block_size,
            relabel_row
        );
    }
    return form_id;
}



// TODO review

template<typename IDType>
HandAndCommunityCards
CanonicalFormCardsT<IDType>::cardsToCanonicalFormStageIndependentHandFirstHeuristic(
    span<const uint8_t> cards
) {
    throw logic_error(
        "cardsToCanonicalFormStageIndependentHandFirstHeuristic is disabled: "
        "hand-first incremental relabel does not match block canonicalization "
        "(see canonical_benchmark_state_indep_solver_exec)."
    );

#if 0
    if (cards.size() != 2 &&
        !(2 + 3 <= cards.size() && cards.size() <= 2 + 5)
    ) {
        throw invalid_argument(
            "cardsToCanonicalFormStageIndependentHandFirstHeuristic: invalid cards size"
        );
    }

    HandAndCommunityCards out(cards);
    const size_t n_cards = cards.size();
    uint8_t* data = out.data();

    uint8_t missing_value = numeric_limits<uint8_t>::max();
    array<uint8_t, 4> suit_relabel = {
        missing_value,
        missing_value,
        missing_value,
        missing_value
    };

    // figure out the relabel defined by the hand, first 2 cards
    sort2(data[0], data[1]);
    uint8_t suit_0 = data[0] % 4;
    uint8_t suit_1 = data[1] % 4;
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
    sortCardsInPlace(data + 2, n_cards - 2);

    for (size_t i = 2; i < n_cards; i++) {
        uint8_t suit = data[i] % 4;
        if (suit_relabel[suit] == missing_value) {
            suit_relabel[suit] = next_suit_idx;
            next_suit_idx++;
        }
    }

    for (size_t i = 0; i < n_cards; i++) {
        data[i] = relabelCard(data[i], suit_relabel);
    }
    // as "sort is more complicated", we need to sort the community cards again
    sortCardsInPlace(data + 2, n_cards - 2);

    return out;
#endif
}




// Explicit instantiations: default uint64_t key and a wide 128-bit key (perf comparison).
template class CanonicalFormCardsT<uint64_t>;
template class CanonicalFormCardsT<unsigned __int128>;
