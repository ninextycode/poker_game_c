#pragma once

#include "hand_data/hand.h"
#include <vector>
#include <array>
#include <cstddef>
#include <cstdint>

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

    static vector<uint8_t> cardBlocksToCanonicalForm(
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

    static uint64_t getCardsFormId(const uint8_t* cards, size_t size);  // max 11 cards total supported

private:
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

    static vector<RelabeledHand> relabelSuitsInHands(
        const vector<Hand>& hands,
        const array<uint8_t, 4>& suit_relabel
    );

    static uint64_t getHandsFormId(const vector<Hand>& hands);
    static uint64_t getCardBlocksFormId(const vector<vector<uint8_t>>& card_blocks);
    static const array<array<uint8_t, 4>, 24> suit_relabels;
};