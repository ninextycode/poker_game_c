#pragma once

#include "hand_data/hand.h"
#include <vector>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

// Packed card keys (`getCardsFormId`, `getCardBlocksFormId`) encode sequences as a base-52 integer
// in IDType. The maximum number of cards per key is `CanonicalFormCardsT<IDType>::k_max_packed_cards`
// (11 for uint64_t, 22 for unsigned __int128). Helpers that fold many players' hands plus the board
// into a single key hit overflow sooner and are only reliable for small player counts.

using namespace std;

template<typename IDType = uint64_t>
class CanonicalFormCardsT {
public:
    enum class CanonicalFormType {
        STAGE_DEPENDENT,
        STAGE_INDEPENDENT
    };

    static vector<uint8_t> cardsToCanonicalForm(
        const vector<uint8_t>& cards,
        CanonicalFormType canonical_form_type = CanonicalFormType::STAGE_DEPENDENT
    );

    static vector<uint8_t> cardsToCanonicalFormStageIndependent(
        vector<uint8_t> cards
    );

    static vector<uint8_t> cardBlocksToCanonicalForm(
        const vector<uint8_t>& cards,
        const vector<int>& block_starts
    );

    static Hand handToCanonicalForm(const Hand& hand);

    struct RelabeledHand {
        Hand hand;
        int original_index;
        IDType hand_id;
    };

    struct RelabeledHandsAndBoard {
        vector<RelabeledHand> hands;
        vector<uint8_t> community_cards;
        IDType form_id;
    };

    static RelabeledHandsAndBoard handsAndBoardToCanonical(
        const vector<Hand>& hands,
        const vector<uint8_t>& community_cards,
        CanonicalFormType canonical_form_type = CanonicalFormType::STAGE_DEPENDENT
    );

    /** `canon` must come from `handsAndBoardToCanonical` with the same `hands` / `community` inputs. */
    static bool isCanonicalHandsAndBoard(
        const RelabeledHandsAndBoard& canon,
        const vector<Hand>& hands,
        const vector<uint8_t>& community_cards
    );

    /** True if `hands` / `community_cards` already equal the chosen canonical relabeling (no cheaper isomorphism). */
    static bool isCanonicalHandsAndBoard(
        const vector<Hand>& hands,
        const vector<uint8_t>& community_cards,
        CanonicalFormType canonical_form_type = CanonicalFormType::STAGE_INDEPENDENT
    );

    // Note - the existence of a card with id = 0 makes it so that
    // the ID is unique only if the numver of cards is given
    // otherwise, the id of a set of cards does not change if we 
    // append a card with id = 0 to the front of the set
    // ID = 0 being the 2 of spades
    static IDType getCardsFormId(const uint8_t* cards, size_t size);
    static IDType getCardsFormId(const Hand& hand);
    static IDType getCardsFormId(const vector<uint8_t>& cards);
    /** Inverse of getCardsFormId for fixed `size` (same card order: index 0 is high base-52 digit). */
    static vector<uint8_t> getCardsById(IDType id, size_t size);

    static IDType getCardsFormId(
        const uint8_t* cards, size_t size, const array<uint8_t, 4>& suit_relabel
    );

    static IDType getTwoCardsFormId(
        const uint8_t* cards, const array<uint8_t, 4>& suit_relabel
    );

    static IDType getThreeCardsFormId(
        const uint8_t* cards, const array<uint8_t, 4>& suit_relabel
    );

    static IDType getFourCardsFormId(
        const uint8_t* cards, const array<uint8_t, 4>& suit_relabel
    );

    static IDType getFiveCardsFormId(
        const uint8_t* cards, const array<uint8_t, 4>& suit_relabel
    );

    static IDType getHandFormId(
        const Hand& hand, const array<uint8_t, 4>& suit_relabel
    );

    /** Scalar minimized by `handsAndBoardToCanonical` over all suit relabels (hands prefix, then board). */
    static IDType getHandsAndBoardFormId(const vector<RelabeledHand>& hands, const vector<uint8_t>& board);

    static void sort2(uint8_t& x, uint8_t& y);
    static void sort3(uint8_t& a, uint8_t& b, uint8_t& c);
    static void sort4(uint8_t& a, uint8_t& b, uint8_t& c, uint8_t& d);
    static void sort5(uint8_t& a, uint8_t& b, uint8_t& c, uint8_t& d, uint8_t& e);
    static void sortCardsInPlace(uint8_t* cards, size_t size);

    static IDType pow52(size_t len);

private:
    // Fixed-capacity block partition used in place of a heap vector<int>. A deal never has more
    // than hand + flop + turn + river boundaries, so 8 slots is ample.
    struct CanonicalBlockStarts {
        array<int, 8> starts{};
        int count = 0;
        int size() const { return count; }
        int operator[](int i) const { return starts[static_cast<size_t>(i)]; }
        void add(int v) { starts[static_cast<size_t>(count++)] = v; }
        int back() const { return starts[static_cast<size_t>(count - 1)]; }
    };

    static vector<uint8_t> cardBlocksToCanonicalFormUnsafe(
        const vector<uint8_t>& cards,
        const CanonicalBlockStarts& block_starts
    );

    static vector<uint8_t> relabelSuitsHandBoard(
        const vector<uint8_t>& cards,
        const array<uint8_t, 4>& suit_relabel,
        CanonicalFormType canonical_form_type = CanonicalFormType::STAGE_DEPENDENT
    );

    // `block_starts` must already be a full partition ([0, ..., cards.size()]).
    static vector<uint8_t> relabelSuitsInBlocks(
        const vector<uint8_t>& cards,
        const CanonicalBlockStarts& block_starts,
        const array<uint8_t, 4>& suit_relabel,
        bool sort = true
    );

    static vector<uint8_t> relabelSuitsInBlocks(
        const vector<uint8_t>& cards,
        const CanonicalBlockStarts& block_starts,
        const array<uint8_t, 52>& relabel_row,
        bool sort = true
    );

    static void relabelSuitsInBlock(
        uint8_t* cards, size_t size,
        const array<uint8_t, 4>& suit_relabel,
        bool sort = true
    );

    static void relabelSuitsInBlock(
        uint8_t* cards, size_t size,
        const array<uint8_t, 52>& relabel_row,
        bool sort = true
    );

    static IDType getHandsFormId(const vector<RelabeledHand>& relabeled_hands);
    static IDType getHandsFormId(const vector<Hand>& hands, const array<uint8_t, 4>& suit_relabel);

    static vector<RelabeledHand> relabelSuitsInHands(
        const vector<Hand>& hands,
        const array<uint8_t, 4>& suit_relabel
    );

    static vector<RelabeledHand> relabelSuitsInHands(
        const vector<Hand>& hands,
        const array<uint8_t, 52>& relabel_row
    );

    static IDType getHandsFormId(const vector<Hand>& hands);
    static IDType getCardBlocksFormId(const vector<vector<uint8_t>>& card_blocks);

    static CanonicalBlockStarts adjustBlockStarts(
        const vector<int>& block_starts,
        size_t cards_size
    );

    // Hot-path variants using a precomputed `relabel_lookup` row instead of the 4-entry suit map.
    // Output matches the suit-array overloads; used by canonicalization search loops.
    static IDType getCardsFormIdLookup(
        const uint8_t* cards, size_t size, const array<uint8_t, 52>& relabel_row
    );
    static IDType getHandsFormIdLookup(
        const vector<Hand>& hands, const array<uint8_t, 52>& relabel_row
    );
    static IDType getCardBlocksFormIdLookup(
        const uint8_t* cards,
        const CanonicalBlockStarts& adjusted_blocks,
        const array<uint8_t, 52>& relabel_row
    );

    /** Largest n with 52^n <= numeric_limits<IDType>::max() + 1. */
    static consteval size_t maxPackedCardsForKey() {
        constexpr IDType k_max = numeric_limits<IDType>::max();
        size_t n = 0;
        IDType p = IDType(1);
        for (;;) {
            const IDType next = p * IDType(52);
            if (next / IDType(52) != p || next > k_max) {
                break;
            }
            ++n;
            p = next;
        }
        return n;
    }

    static constexpr size_t k_max_packed_cards = maxPackedCardsForKey();
    static constexpr size_t k_pow52_table_size = k_max_packed_cards + 1;  // 52^0 .. 52^n

    static constexpr uint8_t relabelCard(uint8_t card, const array<uint8_t, 4>& suit_relabel);

    static constexpr array<array<uint8_t, 4>, 24> suit_relabels = {{
        {0, 1, 2, 3}, {0, 1, 3, 2}, {0, 2, 1, 3}, {0, 2, 3, 1}, {0, 3, 1, 2}, {0, 3, 2, 1},
        {1, 0, 2, 3}, {1, 0, 3, 2}, {1, 2, 0, 3}, {1, 2, 3, 0}, {1, 3, 0, 2}, {1, 3, 2, 0},
        {2, 0, 1, 3}, {2, 0, 3, 1}, {2, 1, 0, 3}, {2, 1, 3, 0}, {2, 3, 0, 1}, {2, 3, 1, 0},
        {3, 0, 1, 2}, {3, 0, 2, 1}, {3, 1, 0, 2}, {3, 1, 2, 0}, {3, 2, 0, 1}, {3, 2, 1, 0}
    }};

    // relabel_lookup[idx][card] == relabelCard(card, suit_relabels[idx]).
    static constexpr array<array<uint8_t, 52>, 24> relabel_lookup = []() {
        array<array<uint8_t, 52>, 24> lookup{};
        for (size_t i = 0; i < 24; ++i) {
            for (int c = 0; c < 52; ++c) {
                // Card id: rank in upper bits (c & ~3), suit in low 2 bits (c & 3).
                // Keep rank, replace suit with suit_relabels[i][old_suit].
                lookup[i][c] = uint8_t((c & ~3) + suit_relabels[i][c & 3]);
            }
        }
        return lookup;
    }();
};

// Default instantiation keeps existing call sites (`CanonicalFormCards::...`) working unchanged.
using CanonicalFormCards = CanonicalFormCardsT<uint64_t>;
