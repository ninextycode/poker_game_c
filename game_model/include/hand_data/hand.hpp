// Inline/constexpr implementation for Hand.
#pragma once

#include "hand_data/hand.h"

#include <algorithm>
#include <stdexcept>

// --- Hand: trivial/constexpr ---------------------------------------------------

inline constexpr Hand::Hand(uint8_t card0, uint8_t card1) noexcept : cards_{card0, card1} {}

inline constexpr uint8_t& Hand::operator[](size_t i) noexcept { return cards_[i]; }
inline constexpr const uint8_t& Hand::operator[](size_t i) const noexcept { return cards_[i]; }

inline constexpr uint8_t* Hand::data() noexcept { return cards_.data(); }
inline constexpr const uint8_t* Hand::data() const noexcept { return cards_.data(); }

inline constexpr Hand::iterator Hand::begin() noexcept { return cards_.begin(); }
inline constexpr Hand::const_iterator Hand::begin() const noexcept { return cards_.begin(); }
inline constexpr Hand::iterator Hand::end() noexcept { return cards_.end(); }
inline constexpr Hand::const_iterator Hand::end() const noexcept { return cards_.end(); }

inline constexpr size_t Hand::size() noexcept { return 2; }

inline constexpr strong_ordering operator<=>(const Hand& lhs, const Hand& rhs) noexcept {
    auto cmp0 = lhs[0] <=> rhs[0];
    if (cmp0 != 0) {
        return cmp0;
    } else {
        return lhs[1] <=> rhs[1];
    }
}

inline constexpr uint16_t Hand::toUint16() const {
    return (static_cast<uint16_t>(cards_[0]) << 8) | static_cast<uint16_t>(cards_[1]);
}

inline constexpr int Hand::toBase52() const { return cards_[0] * 52 + cards_[1]; }

inline constexpr Hand Hand::fromBase52(int base52) { return Hand(base52 % 52, base52 / 52); }

inline constexpr Hand Hand::sorted() const {
    return Hand(std::min(cards_[0], cards_[1]), std::max(cards_[0], cards_[1]));
}

inline constexpr array<uint8_t, 2>& Hand::toArray() noexcept { return cards_; }
inline constexpr const array<uint8_t, 2>& Hand::toArray() const noexcept { return cards_; }

inline constexpr std::span<const uint8_t> Hand::span() const noexcept { return cards_; }

inline constexpr Hand Hand::fromUint16(uint16_t value) {
    return Hand(static_cast<uint8_t>((value >> 8) & 0xFF), static_cast<uint8_t>(value & 0xFF));
}

inline constexpr Hand Hand::fromArray(array<uint8_t, 2> cards) noexcept { return Hand(std::move(cards)); }

inline constexpr Hand::Hand(array<uint8_t, 2> cards) noexcept : cards_(std::move(cards)) {}

// --- 1326 mapping ---------------------------------------------------------------

inline constexpr int Hand::to1326Index(uint8_t card1, uint8_t card2) {
    if (card1 == card2) {
        throw std::invalid_argument("Hand::to1326Index: duplicate card");
    }
    const uint8_t high = std::max(card1, card2);
    const uint8_t low = std::min(card1, card2);
    const size_t pairs_before_this_low = static_cast<size_t>(low) * (103u - low) / 2u;
    const size_t offset_within_low = static_cast<size_t>(high) - static_cast<size_t>(low) - 1u;
    return static_cast<int>(pairs_before_this_low + offset_within_low);
}

inline constexpr int Hand::to1326Index(const Hand& hand) { return to1326Index(hand[0], hand[1]); }

inline constexpr int Hand::to1326Index() const { return to1326Index(*this); }


namespace hand_table {
inline constexpr array<Hand, 1326> k_from1326_index_table = []() constexpr {
    array<Hand, 1326> index_to_hand{};
    size_t idx = 0;
    for (uint8_t low = 0; low < 52; ++low) {
        for (uint8_t high = low + 1; high < 52; ++high) {
            index_to_hand[idx] = Hand{low, high};
            ++idx;
        }
    }
    return index_to_hand;
}();
} // namespace hand_table

inline constexpr Hand Hand::from1326Index(size_t index) {
    if (index >= 1326) {
        throw std::invalid_argument("Hand::from1326Index: index out of range");
    }
    return hand_table::k_from1326_index_table[index];
}

// --- 169 mapping ----------------------------------------------------------------

inline constexpr int Hand::to169Index(uint8_t rank1, uint8_t rank2, bool suited) {
    const uint8_t rh = std::max(rank1, rank2);
    const uint8_t rl = std::min(rank1, rank2);
    if (rh > 12 || rl > 12) {
        throw std::invalid_argument("Hand::to169Index: rank out of range");
    }
    if (rh == rl) {
        return int(rh) * 13 + int(rh);
    }
    if (suited) {
        return int(rh) * 13 + int(rl);
    }
    return int(rl) * 13 + int(rh);
}

inline constexpr int Hand::to169Index(const Hand& h) {
    const uint8_t r0 = static_cast<uint8_t>(h[0] / 4);
    const uint8_t r1 = static_cast<uint8_t>(h[1] / 4);
    if (r0 == r1) {
        return static_cast<int>(r0) * 13 + static_cast<int>(r0);
    }
    const uint8_t s0 = static_cast<uint8_t>(h[0] % 4);
    const uint8_t s1 = static_cast<uint8_t>(h[1] % 4);
    return to169Index(r0, r1, s0 == s1);
}

inline constexpr int Hand::to169Index() const { return to169Index(*this); }

// --- helpers -------------------------------------------------------------------

inline array<int, 2> toIntHand(const Hand& hand) { return array<int, 2>({int(hand[0]), int(hand[1])}); }

inline size_t HandHash::operator()(const Hand& h) const noexcept { return h.toUint16(); }

inline size_t HandVectorHash::operator()(const vector<Hand>& v) const noexcept {
    size_t h = v.size();
    for (const Hand& hand : v) {
        const size_t hand_hash = gtl::Hash<uint16_t>{}(hand.toUint16());
        h = gtl::HashState::combine(h, hand_hash);
    }
    return h;
}
