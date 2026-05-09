#pragma once

#include "hand_data/hand.h"
#include <vector>
#include <array>
#include <cstddef>
#include <cstdint>

// Packed card keys (`getCardsFormId`, `getCardBlocksFormId`) encode sequences as a base-52 integer
// in uint64_t. That stays well-defined for at most 11 card indices (52^11 < 2^64; a 12th would
// overflow). Call sites must keep total card count within that budget. Helpers that fold many
// players' hands plus the board into a single uint64_t hit overflow sooner and are only reliable
// for small player counts unless comparison is changed to lexicographic / wider integers.

using namespace std;

class CanonicalFormCards {
public:
    enum class CanonicalFormType {
        STAGE_DEPENDENT,
        STAGE_INDEPENDENT
    };

    static vector<uint8_t> cardsToCanonicalForm(
        const vector<uint8_t>& cards,
        CanonicalFormType canonical_form_type = CanonicalFormType::STAGE_DEPENDENT
    );

    static vector<uint8_t> cardsToCanonicalForm_old(
        const vector<uint8_t>& cards,
        CanonicalFormType canonical_form_type = CanonicalFormType::STAGE_DEPENDENT
    );

    static vector<uint8_t> cardBlocksToCanonicalForm(
        const vector<uint8_t>& cards,
        const vector<int> block_starts
    );

    static vector<uint8_t> cardBlocksToCanonicalForm_old(
        const vector<uint8_t>& cards,
        const vector<int> block_starts
    );

    struct RelabeledHand {
        Hand hand;
        int original_index;
        uint64_t hand_id;
    };

    struct RelabeledHandsAndBoard {
        vector<RelabeledHand> hands;
        vector<uint8_t> community_cards;
        uint64_t form_id;
    };

    static RelabeledHandsAndBoard handsAndBoardToCanonical(
        const vector<Hand>& hands,
        const vector<uint8_t>& community_cards,
        CanonicalFormType canonical_form_type = CanonicalFormType::STAGE_DEPENDENT
    );

    static RelabeledHandsAndBoard handsAndBoardToCanonical_old(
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
    static uint64_t getCardsFormId(const uint8_t* cards, size_t size);
    /** Inverse of getCardsFormId for fixed `size` (same card order: index 0 is high base-52 digit). */
    static vector<uint8_t> getCardsById(uint64_t id, size_t size);

    static uint64_t getCardsFormId(
        const uint8_t* cards, size_t size, const array<uint8_t, 4>& suit_relabel
    );

    static uint64_t getTwoCardsFormId(
        const uint8_t* cards, const array<uint8_t, 4>& suit_relabel
    );

    static uint64_t getThreeCardsFormId(
        const uint8_t* cards, const array<uint8_t, 4>& suit_relabel
    );

    static uint64_t getFourCardsFormId(
        const uint8_t* cards, const array<uint8_t, 4>& suit_relabel
    );

    static uint64_t getFiveCardsFormId(
        const uint8_t* cards, const array<uint8_t, 4>& suit_relabel
    );

    static uint64_t getHandFormId(
        const Hand& hand, const array<uint8_t, 4>& suit_relabel
    );

    /** Scalar minimized by `handsAndBoardToCanonical` over all suit relabels (hands prefix, then board). */
    static uint64_t getHandsAndBoardFormId(const vector<RelabeledHand>& hands, const vector<uint8_t>& board);

private:
    static vector<uint8_t> cardBlocksToCanonicalFormUnsafe(
        const vector<uint8_t>& cards,
        const vector<int> full_block_starts
    );

    static vector<uint8_t> relabelSuitsHandBoard(
        const vector<uint8_t>& cards,
        const array<uint8_t, 4>& suit_relabel,
        CanonicalFormType canonical_form_type = CanonicalFormType::STAGE_DEPENDENT
    );

    static vector<uint8_t> relabelSuitsInBlocks(
        const vector<uint8_t>& cards,
        const vector<int> block_starts,
        const array<uint8_t, 4>& suit_relabel,
        bool sort = true
    );

    static void relabelSuitsInBlock(
        uint8_t* cards, size_t size,
        const array<uint8_t, 4>& suit_relabel,
        bool sort = true
    );

    static uint64_t getHandsFormId(const vector<RelabeledHand>& relabeled_hands);
    static uint64_t getHandsFormId(const vector<Hand>& hands, const array<uint8_t, 4>& suit_relabel);

    static vector<RelabeledHand> relabelSuitsInHands(
        const vector<Hand>& hands,
        const array<uint8_t, 4>& suit_relabel
    );

    static uint64_t getHandsFormId(const vector<Hand>& hands);
    static uint64_t getCardBlocksFormId(const vector<vector<uint8_t>>& card_blocks);

    static vector<int> adjustBlockStarts(
        const vector<int> block_starts,
        size_t cards_size
    );

    static uint64_t getCardBlocksFormIdUnsafe(
        const uint8_t* cards, size_t size, 
        const vector<int> adjusted_blocks,
        const array<uint8_t, 4>& suit_relabel
    );

    static inline uint64_t pow52(size_t len) {
        uint64_t p = 1;
        for (; len > 0; --len) { p *= 52; }
        return p;
    }

    static inline constexpr int8_t relabelCard(int8_t card, const array<uint8_t, 4>& suit_relabel) {
        return card - (card % 4) + suit_relabel[card % 4];
    }


    static inline constexpr void cmp_swap(uint8_t& x, uint8_t& y) {
        if (y < x) std::swap(x, y);
    }
    
    static inline constexpr void sort4(uint8_t& a, uint8_t& b, uint8_t& c, uint8_t& d) {
        cmp_swap(a, b);
        cmp_swap(c, d);
        cmp_swap(a, c);
        cmp_swap(b, d);
        cmp_swap(b, c);
    }

    static inline constexpr void sort5(uint8_t& a, uint8_t& b, uint8_t& c, uint8_t& d, uint8_t& e) {
        cmp_swap(a, d);
        cmp_swap(b, e);
        cmp_swap(a, c);
        cmp_swap(b, d);
        cmp_swap(a, b);
        cmp_swap(c, e);
        cmp_swap(b, c);
        cmp_swap(d, e);
        cmp_swap(c, d);
    }

    static const array<array<uint8_t, 4>, 24> suit_relabels;
};