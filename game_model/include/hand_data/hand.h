#pragma once

#include <array>
#include <cstdint>
using namespace std;
typedef array<int, 2> Hand;

// Converts a Hand to a uint8_t array representation.
inline array<uint8_t, 2> toUInt8Hand(const Hand& hand) {
    return array<uint8_t, 2>({(uint8_t)hand[0], (uint8_t)hand[1]});
}