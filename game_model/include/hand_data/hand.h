#pragma once

#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>
#include <gtl/phmap_utils.hpp>
#include "hand_data/card.h"

using namespace std;

class Hand {
public:
    using iterator = array<uint8_t, 2>::iterator;
    using const_iterator = array<uint8_t, 2>::const_iterator;

    constexpr Hand() noexcept = default;
    constexpr Hand(uint8_t card0, uint8_t card1) noexcept;

    constexpr uint8_t& operator[](size_t i) noexcept;
    constexpr const uint8_t& operator[](size_t i) const noexcept;

    constexpr uint8_t* data() noexcept;
    constexpr const uint8_t* data() const noexcept;

    constexpr iterator begin() noexcept;
    constexpr const_iterator begin() const noexcept;
    constexpr iterator end() noexcept;
    constexpr const_iterator end() const noexcept;
    static constexpr size_t size() noexcept;

    friend constexpr bool operator==(const Hand&, const Hand&) noexcept = default;
    friend constexpr strong_ordering operator<=>(const Hand& lhs, const Hand& rhs) noexcept;

    bool intersects(const Hand& other) const;
    bool intersects(const vector<Hand>& hands) const;
    bool intersects(uint8_t card) const;
    bool intersects(const vector<uint8_t>& cards) const;

    string toString() const;
    string toShortString() const;
    
    static Hand fromString(const string& hand_str);

    constexpr uint16_t toUint16() const;

    constexpr int toBase52() const;

    static constexpr Hand fromBase52(int base52);

    constexpr Hand sorted() const;

    // --- 1326 canonical mapping ------------------------------------------------
    // Unordered 2-card hand (c1 != c2) ↔ [0, 1325] with ordering by (low, high).
    // Implementation is table-based (no analytical formula) to keep behavior
    // centralized and consistent across the project.
    static constexpr int to1326Index(uint8_t card1, uint8_t card2);
    static constexpr int to1326Index(const Hand& hand);
    constexpr int to1326Index() const;

    static constexpr Hand from1326Index(size_t index);

    // --- 169 canonical (13×13) mapping ----------------------------------------
    // Preflop 13×13 matrix (169 cells): diagonal = pairs; for ranks r_hi > r_lo,
    // suited at (r_hi, r_lo), offsuit at (r_lo, r_hi). Flat index row-major.
    static constexpr int to169Index(uint8_t rank1, uint8_t rank2, bool suited);
    static constexpr int to169Index(const Hand& h);
    constexpr int to169Index() const;

    constexpr array<uint8_t, 2>& toArray() noexcept;
    constexpr const array<uint8_t, 2>& toArray() const noexcept;
    constexpr std::span<const uint8_t> span() const noexcept;

    static constexpr Hand fromUint16(uint16_t value);

    static constexpr Hand fromArray(array<uint8_t, 2> cards) noexcept;


private:
    // keep the constructor private to avoid ambiguity with the constructor that takes initializer list
    constexpr Hand(array<uint8_t, 2> cards) noexcept;
    array<uint8_t, 2> cards_{Card::NOT_SET, Card::NOT_SET};
};

extern const Hand EMPTY_HAND;
extern const int EMPTY_HAND_INDEX;

inline array<int, 2> toIntHand(const Hand& hand);

struct HandHash {
    size_t operator()(const Hand& h) const noexcept;
};

struct HandVectorHash {
    size_t operator()(const vector<Hand>& v) const noexcept;
};

#include "hand_data/hand.hpp"
