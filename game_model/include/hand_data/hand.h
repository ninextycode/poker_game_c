#pragma once

#include <array>
#include <cstdint>
#include "hand_data/card.h"
using namespace std;
typedef array<uint8_t, 2> Hand;

static constexpr Hand EMPTY_HAND = {Card::NOT_SET, Card::NOT_SET};
static constexpr int EMPTY_HAND_INDEX = Card::NOT_SET * 52 + Card::NOT_SET;

// Converts a Hand to a uint8_t array representation.
// inline array<uint8_t, 2> toUInt8Hand(const Hand& hand) {
//     return array<uint8_t, 2>({(uint8_t)hand[0], (uint8_t)hand[1]});
// }

// Converts a Hand to an int array representation.
inline array<int, 2> toIntHand(const Hand& hand) {
    return array<int, 2>({(int)hand[0], (int)hand[1]});
}