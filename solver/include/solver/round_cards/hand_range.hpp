#pragma once

#include "solver/round_cards/hand_range.h"

#include <cstddef>
#include <cstdint>

constexpr size_t HandRange::handToIndex(const Hand& hand) {
    return static_cast<size_t>(Hand::to1326Index(hand));
}

constexpr size_t HandRange::handToIndex(uint8_t card1, uint8_t card2) {
    return static_cast<size_t>(Hand::to1326Index(card1, card2));
}

constexpr Hand HandRange::indexToHand(size_t index) {
    return Hand::from1326Index(index);
}
