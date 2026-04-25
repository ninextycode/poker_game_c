#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>
#include <gtl/phmap_utils.hpp>
#include "hand_data/card.h"

using namespace std;

class Hand {
public:
    using value_type = uint8_t;
    using iterator = array<uint8_t, 2>::iterator;
    using const_iterator = array<uint8_t, 2>::const_iterator;

    constexpr Hand() noexcept = default;
    constexpr Hand(uint8_t card0, uint8_t card1) noexcept : cards_{card0, card1} {}

    constexpr uint8_t& operator[](size_t i) noexcept { return cards_[i]; }
    constexpr const uint8_t& operator[](size_t i) const noexcept { return cards_[i]; }

    constexpr uint8_t* data() noexcept { return cards_.data(); }
    constexpr const uint8_t* data() const noexcept { return cards_.data(); }

    constexpr iterator begin() noexcept { return cards_.begin(); }
    constexpr const_iterator begin() const noexcept { return cards_.begin(); }
    constexpr iterator end() noexcept { return cards_.end(); }
    constexpr const_iterator end() const noexcept { return cards_.end(); }
    static constexpr size_t size() noexcept { return 2; }

    friend constexpr bool operator==(const Hand&, const Hand&) noexcept = default;
    friend constexpr bool operator<(const Hand& lhs, const Hand& rhs) noexcept {
        return lhs.toUint16() < rhs.toUint16();
    }


    constexpr string toString() const noexcept {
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

    constexpr string toShortString() const noexcept {
        uint8_t rank1 = cards_[0] / 4;
        uint8_t rank2 = cards_[1] / 4;
        uint8_t suit1 = cards_[0] % 4;
        uint8_t suit2 = cards_[1] % 4;
        
        string postfix = rank1 == rank2 ? "" : (suit1 == suit2 ? "s" : "o");
        return string{Card::rankToChar(rank1), Card::rankToChar(rank2)} + postfix;
    }
    
    static constexpr Hand fromString(const string& hand_str) noexcept {
        return Hand(Card::cardStringToIndex(hand_str.substr(0, 2)), Card::cardStringToIndex(hand_str.substr(2, 2)));
    }

    constexpr uint16_t toUint16() const {
        return (
            (static_cast<uint16_t>(cards_[0]) << 8)
             | (static_cast<uint16_t>(cards_[1]))
        );
    }

    constexpr int toBase52() const {
        return cards_[0] * 52 + cards_[1];
    }

    static constexpr Hand fromBase52(int base52) {
        return Hand(base52 % 52, base52 / 52);
    }

    constexpr Hand sorted() const {
        return Hand(min(cards_[0], cards_[1]), max(cards_[0], cards_[1]));
    }

    constexpr array<uint8_t, 2>& toArray() noexcept { return cards_; }
    constexpr const array<uint8_t, 2>& toArray() const noexcept { return cards_; }

    static constexpr Hand fromUint16(uint16_t value) {
        return Hand(
            static_cast<uint8_t>((value >> 8) & 0xFF),
            static_cast<uint8_t>(value & 0xFF)
        );
    }

    static constexpr Hand fromArray(array<uint8_t, 2> cards) noexcept {
        return Hand(std::move(cards));
    }


private:
    // keep the constructor private to avoid ambiguity with the constructor that takes initializer list
    constexpr Hand(array<uint8_t, 2> cards) noexcept : cards_(std::move(cards)) {}
    array<uint8_t, 2> cards_{Card::NOT_SET, Card::NOT_SET};
};

static constexpr Hand EMPTY_HAND = Hand(Card::NOT_SET, Card::NOT_SET);
static constexpr int EMPTY_HAND_INDEX = Card::NOT_SET * 52 + Card::NOT_SET;

inline array<int, 2> toIntHand(const Hand& hand) {
    return array<int, 2>({(int)hand[0], (int)hand[1]});
}

struct HandHash {
    size_t operator()(const Hand& h) const noexcept {
        return h.toUint16();
    }
};

struct HandVectorHash {
    size_t operator()(const vector<Hand>& v) const noexcept {
        size_t h = v.size();
        for (const Hand& hand : v) {
            size_t hand_hash = gtl::Hash<uint16_t>{}(hand.toUint16());
            h = gtl::HashState::combine(h, hand_hash);
        }
        return h;
    }
};
