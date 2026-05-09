// Out-of-line (non-constexpr) implementation for Hand.

#include "hand_data/hand.h"

const Hand EMPTY_HAND = Hand(Card::NOT_SET, Card::NOT_SET);
const int EMPTY_HAND_INDEX = Card::NOT_SET * 52 + Card::NOT_SET;

string Hand::toString() const {
    string c1 = "--";
    if (cards_[0] != Card::NOT_SET) {
        c1 = Card::cardIndexToString(cards_[0]);
    }
    string c2 = "--";
    if (cards_[1] != Card::NOT_SET) {
        c2 = Card::cardIndexToString(cards_[1]);
    }
    return c1 + c2;
}

string Hand::toShortString() const {
    const uint8_t rank1 = static_cast<uint8_t>(cards_[0] / 4);
    const uint8_t rank2 = static_cast<uint8_t>(cards_[1] / 4);
    const uint8_t suit1 = static_cast<uint8_t>(cards_[0] % 4);
    const uint8_t suit2 = static_cast<uint8_t>(cards_[1] % 4);

    const string postfix = (rank1 == rank2) ? "" : ((suit1 == suit2) ? "s" : "o");
    return string{Card::rankToChar(rank1), Card::rankToChar(rank2)} + postfix;
}

Hand Hand::fromString(const string& hand_str) {
    return Hand(
        Card::cardStringToIndex(hand_str.substr(0, 2)),
        Card::cardStringToIndex(hand_str.substr(2, 2))
    );
}
