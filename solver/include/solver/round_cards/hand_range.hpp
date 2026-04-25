#pragma once

#include "solver/round_cards/hand_range.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <stdexcept>

constexpr size_t HandRange::handToIndex(const Hand& hand) {
    return handToIndex(hand[0], hand[1]);
}

constexpr size_t HandRange::handToIndex(uint8_t card1, uint8_t card2) {
    if (card1 == card2) {
        throw std::invalid_argument("HandRange::handToIndex: duplicate card");
    }
    const uint8_t high = std::max(card1, card2);
    const uint8_t low = std::min(card1, card2);
    // Same order as getHandByIndex: outer low ascending, inner high ascending.
    const size_t pairs_before_this_low = low * (103u - low) / 2u;
    const size_t offset_within_low = high - low - 1u;
    return pairs_before_this_low + offset_within_low;
}

constexpr Hand HandRange::indexToHand(size_t index) {
    if (index >= 1326) {
        throw std::invalid_argument("HandRange::indexToHand: index out of range");
    }
    uint8_t lo = 0;
    while (lo < 51 && (lo + 1u) * (102u - lo) / 2u <= index) {
        ++lo;
    }
    const size_t block_start = lo * (103u - lo) / 2u;
    const uint8_t hi = static_cast<uint8_t>(lo + 1 + (index - block_start));
    return Hand{lo, hi};
}
