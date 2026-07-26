#pragma once

#include "hand_data/hand.h"
#include <vector>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include "community_cards.h"

// Packed card keys (`getCardsFormId`) encode sequences as a base-52 integer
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

    static HandAndCommunityCards cardsToCanonicalForm(
        span<const uint8_t> cards,
        CanonicalFormType canonical_form_type = CanonicalFormType::STAGE_DEPENDENT
    );

    // input is copied internally; span avoids forcing a heap buffer at call sites
    static HandAndCommunityCards cardsToCanonicalFormStageIndependent(
        span<const uint8_t> cards
    );

    static HandAndCommunityCards cardsToCanonicalFormStageDependent(
        span<const uint8_t> cards
    );

    /** Generic block-loop reference path for consistency checks (not the production hot path). */
    static HandAndCommunityCards cardsToCanonicalFormGenericBlockLoop(
        span<const uint8_t> cards,
        CanonicalFormType canonical_form_type
    );

    static Hand handToCanonicalForm(const Hand& hand);

    struct RelabeledHand {
        Hand hand;
        int original_index;
    };

    struct RelabeledHandsAndBoard {
        vector<RelabeledHand> hands;
        CommunityCards community_cards;
        IDType form_id;
    };

    static RelabeledHandsAndBoard handsAndBoardToCanonical(
        span<const Hand> hands,
        span<const uint8_t> community_cards,
        CanonicalFormType canonical_form_type = CanonicalFormType::STAGE_DEPENDENT
    );

    /** `canon` must come from `handsAndBoardToCanonical` with the same `hands` / `community` inputs. */
    static bool isCanonicalHandsAndBoard(
        const RelabeledHandsAndBoard& canon,
        span<const Hand> hands,
        span<const uint8_t> community_cards
    );

    /** True if `hands` / `community_cards` already equal the chosen canonical relabeling (no cheaper isomorphism). */
    static bool isCanonicalHandsAndBoard(
        span<const Hand> hands,
        span<const uint8_t> community_cards,
        CanonicalFormType canonical_form_type = CanonicalFormType::STAGE_INDEPENDENT
    );

    // Note - the existence of a card with id = 0 makes it so that
    // the ID is unique only if the numver of cards is given
    // otherwise, the id of a set of cards does not change if we 
    // append a card with id = 0 to the front of the set
    // ID = 0 being the 2 of spades
    static IDType getCardsFormId(const uint8_t* cards, size_t size);
    static IDType getCardsFormId(const Hand& hand);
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
    static IDType getHandsAndBoardFormId(
        span<const RelabeledHand> hands,
        span<const uint8_t> board
    );

    static void sort2(uint8_t& x, uint8_t& y);
    static void sort3(uint8_t& a, uint8_t& b, uint8_t& c);
    static void sort4(uint8_t& a, uint8_t& b, uint8_t& c, uint8_t& d);
    static void sort5(uint8_t& a, uint8_t& b, uint8_t& c, uint8_t& d, uint8_t& e);
    static void sortCardsInPlace(uint8_t* cards, size_t size);

    static IDType pow52(size_t len);

private:
    // Canonicalization only distinguishes hole cards, flop, turn, and river. The form type
    // determines whether the board is one block or split at street boundaries.
    struct CanonicalBlocks {
        array<size_t, 5> boundaries{};
        size_t count = 0;
        size_t size() const { return count; }
        size_t operator[](size_t i) const { return boundaries[i]; }
        void add(size_t boundary) { boundaries[count++] = boundary; }
    };

    static CanonicalBlocks getBlocksForSizeAndType(
        size_t cards_size,
        CanonicalFormType canonical_form_type,
        bool with_hand_block = true
    );

    static HandAndCommunityCards cardBlocksToCanonicalForm(
        span<const uint8_t> cards,
        const CanonicalBlocks& blocks
    );

    // Narrow tied suit relabels to those minimizing block form id (stack-only).
    static int pickBestAmongTiedRelabelsForBlock(
        const uint8_t* block_ptr,
        size_t block_size,
        array<uint8_t, 24>& tied,
        int n_tied
    );

    // Disabled hand-first incremental relabel (~3% mismatch vs block canonicalization on sizes 5–7).
    // Body kept under #if 0 for salvage review; entry always throws.
    static HandAndCommunityCards cardsToCanonicalFormStageIndependentHandFirstHeuristic(
        span<const uint8_t> cards
    );

    static void relabelSuitsInBlocks(
        span<uint8_t> cards,
        const CanonicalBlocks& blocks,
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

    static vector<RelabeledHand> relabelSuitsInHandsThroughLookup(
        span<const Hand> hands,
        const array<uint8_t, 52>& relabel_row
    );
    // Hot-path variants using a precomputed `relabel_lookup` row instead of the 4-entry suit map.
    // Output matches the suit-array overloads; used by canonicalization search loops.
    static IDType getCardsFormIdThroughLookup(
        const uint8_t* cards, size_t size, const array<uint8_t, 52>& relabel_row
    );
    static IDType getHandsFormIdThroughLookup(
        span<const Hand> hands, const array<uint8_t, 52>& relabel_row
    );
    static IDType getBlocksFormIdThroughLookup(
        span<const uint8_t> cards,
        const CanonicalBlocks& blocks,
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
