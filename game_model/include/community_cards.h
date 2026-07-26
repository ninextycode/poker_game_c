#pragma once

#include "hand_data/card.h"
#include <array>
#include <span>
#include <algorithm>
#include <stdexcept>
#include <cstdint>

using namespace std;

template<size_t N>
class CommunityCardsT {
private:
    array<uint8_t, N> cards_{};
    uint8_t size_ = 0;

public:
    CommunityCardsT() {
        cards_.fill(Card::NOT_SET);
    }

    explicit CommunityCardsT(size_t n) : CommunityCardsT() {
        if (n > N) {
            throw invalid_argument("CommunityCardsT: size exceeds capacity");
        }
        size_ = static_cast<uint8_t>(n);
    }

    explicit CommunityCardsT(std::span<const uint8_t> cards) : CommunityCardsT() {
        if (cards.size() > N) {
            throw invalid_argument("CommunityCardsT: at most N board cards");
        }
        size_ = static_cast<uint8_t>(cards.size());
        copy(cards.begin(), cards.end(), cards_.begin());
    }

    size_t size() const { return size_; }
    bool empty() const { return size_ == 0; }

    uint8_t operator[](size_t i) const { return cards_[i]; }

    uint8_t* data() { return cards_.data(); }
    const uint8_t* data() const { return cards_.data(); }

    std::span<const uint8_t> span() const { return std::span<const uint8_t>(cards_.data(), size_); }
    std::span<uint8_t> span() { return std::span<uint8_t>(cards_.data(), size_); }

    operator std::span<const uint8_t>() const { return span(); }

    bool operator==(const CommunityCardsT& other) const {
        return ranges::equal(span(), other.span());
    }
};

using CommunityCards = CommunityCardsT<5>;
using HandAndCommunityCards = CommunityCardsT<7>;
