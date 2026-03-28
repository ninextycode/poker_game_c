#pragma once

#include "hand_data/hand.h"
#include "solver/rng.h"
#include <array>
#include <cstdint>
#include <unordered_map>

using namespace std;

class HandSampler {
public:
    HandSampler(uint64_t seed);
    ~HandSampler() = default;

    Hand sampleRandomHand();

    void setWeightsByCanonicalPreflop(const unordered_map<string, double>& weights);

    void setWeight(uint8_t card1, uint8_t card2, double weight);
    void setWeight(uint8_t rank1, uint8_t rank2, bool suited, double weight);

    double getWeight(uint8_t card1, uint8_t card2) const;
    double getWeight(uint8_t rank1, uint8_t rank2, bool suited) const;
private:
    uint64_t seed_;
    rng::SplitMix64 rng_;
    size_t handToIndex(uint8_t card1, uint8_t card2) const;
    array<size_t, 12> offsuitHandToIndices(uint8_t rank1, uint8_t rank2) const;
    array<size_t, 4> suitedHandToIndices(uint8_t rank1, uint8_t rank2) const;
    array<size_t, 6> pairHandToIndices(uint8_t rank) const;

    template<size_t N>
    double getMeanWeight(const array<size_t, N>& idxs) const {
        double sum = 0.0;
        for (size_t idx : idxs) { sum += probability_weights_[idx]; }
        return sum / static_cast<double>(idxs.size());
    }

    array<double, 1326> probability_weights_;

    static const array<Hand, 1326> index_to_hand_;
};
