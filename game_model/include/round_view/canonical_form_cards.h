#pragma once

#include <vector>
#include <array>
#include <cstdint>

using namespace std;

class CanonicalFormCards {
public:
    static vector<uint8_t> cardsToCanonicalForm(const vector<int>& cards);
    static vector<uint8_t> cardsToCanonicalForm(const vector<uint8_t>& cards);

    CanonicalFormCards(const vector<int>& cards);
    CanonicalFormCards(const vector<uint8_t>& cards);

    const vector<uint8_t>& getOriginalCards() const;
    const vector<uint8_t>& getCanonicalFormCards() const;

private:
    vector<uint8_t> original_cards_;
    vector<uint8_t> canonical_form_cards_;

    static vector<uint8_t> relabelSuits(const vector<uint8_t>& cards, const array<int, 4>& suit_relabel);
    static uint64_t getCardsFormId(const vector<uint8_t>& cards);
    static const array<array<int, 4>, 24> suit_relabels;
};