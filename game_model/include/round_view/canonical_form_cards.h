#pragma once

#include <vector>
#include <array>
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

private:
    static vector<uint8_t> relabelSuits(
        const vector<uint8_t>& cards,
        const array<uint8_t, 4>& suit_relabel,
        CanonicalFormType canonical_form_type = CanonicalFormType::STAGE_DEPENDENT
    );

    static uint64_t getCardsFormId(const vector<uint8_t>& cards);
    static const array<array<uint8_t, 4>, 24> suit_relabels;
};