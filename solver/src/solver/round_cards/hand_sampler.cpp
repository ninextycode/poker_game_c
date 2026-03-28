#include "solver/round_cards/hand_sampler.h"

#include <algorithm>
#include <stdexcept>

using namespace std;

constinit const array<Hand, 1326> HandSampler::index_to_hand_ = [] {
    array<Hand, 1326> out{};
    size_t i = 0;
    for (uint8_t high = 1; high < 52; ++high) {
        for (uint8_t low = 0; low < high; ++low) {
            out[i] = Hand{low, high};
            ++i;
        }
    }
    return out;
}();

HandSampler::HandSampler(uint64_t seed) : seed_(seed), rng_(seed) {
    probability_weights_.fill(1.0);
}

size_t HandSampler::handToIndex(uint8_t card1, uint8_t card2) const {
    if (card1 == card2) {
        throw invalid_argument("HandSampler::handToIndex: duplicate card");
    }
    const uint8_t high = max(card1, card2);
    const uint8_t low = min(card1, card2);
    return static_cast<size_t>(high) * (high - 1) / 2 + low;
}

array<size_t, 6> HandSampler::pairHandToIndices(uint8_t rank) const {
    if (rank > 12) {
        throw invalid_argument("HandSampler::pairHandToIndices: rank must be in [0, 12]");
    }
    array<size_t, 6> out{};
    size_t k = 0;
    for (uint8_t s1 = 0; s1 < 4; ++s1) {
        for (uint8_t s2 = s1 + 1; s2 < 4; ++s2) {
            const uint8_t c1 = static_cast<uint8_t>(rank * 4 + s1);
            const uint8_t c2 = static_cast<uint8_t>(rank * 4 + s2);
            out[k++] = handToIndex(c1, c2);
        }
    }
    return out;
}

array<size_t, 4> HandSampler::suitedHandToIndices(uint8_t rank1, uint8_t rank2) const {
    const uint8_t r_high = max(rank1, rank2);
    const uint8_t r_low = min(rank1, rank2);
    if (r_high > 12 || r_low > 12) {
        throw invalid_argument("HandSampler::suitedHandToIndices: rank must be in [0, 12]");
    }
    if (r_high == r_low) {
        throw invalid_argument("HandSampler::suitedHandToIndices: suited is undefined for a pocket pair");
    }
    array<size_t, 4> out{};
    for (uint8_t s = 0; s < 4; ++s) {
        const uint8_t c_high = static_cast<uint8_t>(r_high * 4 + s);
        const uint8_t c_low = static_cast<uint8_t>(r_low * 4 + s);
        out[s] = handToIndex(c_high, c_low);
    }
    return out;
}

array<size_t, 12> HandSampler::offsuitHandToIndices(uint8_t rank1, uint8_t rank2) const {
    const uint8_t r_high = max(rank1, rank2);
    const uint8_t r_low = min(rank1, rank2);
    if (r_high > 12 || r_low > 12) {
        throw invalid_argument("HandSampler::offsuitHandToIndices: rank must be in [0, 12]");
    }
    if (r_high == r_low) {
        throw invalid_argument("HandSampler::offsuitHandToIndices: use pairHandToIndices for pairs");
    }
    array<size_t, 12> out{};
    size_t k = 0;
    for (uint8_t s1 = 0; s1 < 4; ++s1) {
        for (uint8_t s2 = 0; s2 < 4; ++s2) {
            if (s1 == s2) { continue; }
            const uint8_t c_high = static_cast<uint8_t>(r_high * 4 + s1);
            const uint8_t c_low = static_cast<uint8_t>(r_low * 4 + s2);
            out[k++] = handToIndex(c_high, c_low);
        }
    }
    return out;
}

void HandSampler::setWeightsByCanonicalPreflop(const unordered_map<string, double>& weights) {
    for (const auto& [canonical_hand, weight] : weights) {
        uint8_t rank1 = Card::charToRank(canonical_hand[0]);
        uint8_t rank2 = Card::charToRank(canonical_hand[1]);
        bool suited =  canonical_hand.size() > 2 && canonical_hand[2] == 's';
        setWeight(rank1, rank2, suited, weight);
    }
}

void HandSampler::setWeight(uint8_t card1, uint8_t card2, double weight) {
    probability_weights_[handToIndex(card1, card2)] = weight;
}

void HandSampler::setWeight(uint8_t rank1, uint8_t rank2, bool suited, double weight) {
    const uint8_t r_high = max(rank1, rank2);
    const uint8_t r_low = min(rank1, rank2);
    if (r_high == r_low) {
        for (size_t idx : pairHandToIndices(r_high)) {
            probability_weights_[idx] = weight;
        }
    } else if (suited) {
        for (size_t idx : suitedHandToIndices(rank1, rank2)) {
            probability_weights_[idx] = weight;
        }
    } else {
        for (size_t idx : offsuitHandToIndices(rank1, rank2)) {
            probability_weights_[idx] = weight;
        }
    }
}

double HandSampler::getWeight(uint8_t card1, uint8_t card2) const {
    return probability_weights_[handToIndex(card1, card2)];
}

double HandSampler::getWeight(uint8_t rank1, uint8_t rank2, bool suited) const {
    const uint8_t r_high = max(rank1, rank2);
    const uint8_t r_low = min(rank1, rank2);
    if (r_high == r_low) {
        const auto idxs = pairHandToIndices(r_high);
        return getMeanWeight(idxs);
    }
    if (suited) {
        const auto idxs = suitedHandToIndices(rank1, rank2);
        return getMeanWeight(idxs);
    }
    const auto idxs = offsuitHandToIndices(rank1, rank2);
    return getMeanWeight(idxs);
}

Hand HandSampler::sampleRandomHand() {
    double sum = 0.0;
    for (double w : probability_weights_) {
        sum += w;
    }
    if (sum <= 0.0) {
        throw runtime_error("HandSampler::sampleRandomHand: total weight is not positive");
    }
    double r = rng_.uniform01() * sum;
    for (size_t i = 0; i < 1326; ++i) {
        r -= probability_weights_[i];
        if (r <= 0.0) {
            return index_to_hand_[i];
        }
    }
    return index_to_hand_[1325];
}
