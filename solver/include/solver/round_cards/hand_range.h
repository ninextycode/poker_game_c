#pragma once

#include "hand_data/hand.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <gtl/phmap_utils.hpp>
#include <optional>
#include <unordered_map>
#include <vector>

using namespace std;

struct HandTupleVectorHash {
    size_t operator()(const vector<Hand>& v) const noexcept {
        size_t h = v.size();
        for (const Hand& hand : v) {
            uint16_t hand_val = static_cast<uint16_t>(hand[0]) | (static_cast<uint16_t>(hand[1]) << 8);
            size_t hand_hash = gtl::Hash<uint16_t>{}(hand_val);
            h = gtl::HashState::combine(h, hand_hash);
        }
        return h;
    }
};


class HandRange {
public:
    HandRange();
    ~HandRange() = default;

    void setWeightsByCanonicalPreflop(const unordered_map<string, double>& weights);

    void setWeight(uint8_t card1, uint8_t card2, double weight);
    void setWeight(uint8_t rank1, uint8_t rank2, bool suited, double weight);

    double getWeight(uint8_t card1, uint8_t card2) const;
    double getWeight(uint8_t rank1, uint8_t rank2, bool suited) const;

    static Hand getHandByIndex(size_t index);

    double getWeightByIndex(size_t index) const;

    static array<Hand, 1326> getHandsByIndices();
    array<double, 1326> getProbabilities(const vector<uint8_t>& dead_cards = {}) const;

    /// Joint distribution over full deals: P(h1,..,hn) ∝ ∏ᵢ wᵢ(hᵢ), restricted to disjoint
    /// hands and excluding dead cards; normalized to sum 1 (empty if no valid deal).
    using JointProbabilityMap = unordered_map<vector<Hand>, double, HandTupleVectorHash>;
    static JointProbabilityMap getJointProbability(
        const vector<HandRange>& ranges,
        const vector<uint8_t>& dead_cards = {}
    );

    /** Number of disjoint joint outcomes with positive weight (same support as `getJointProbability`). */
    static uint64_t countJointSupport(
        const vector<HandRange>& ranges,
        const vector<uint8_t>& dead_cards = {}
    );

private:
    class IterateJointHands {
    public:
        IterateJointHands(const vector<HandRange>& ranges, const vector<uint8_t>& dead_cards);
        vector<Hand> getHands() const;
        double getWeightProduct() const;
        bool advance();
        bool hasValue() const;
    private:
        const vector<HandRange>& ranges_;
        
        vector<size_t> indices_;
        optional<vector<Hand>> hands_;
        optional<double> weight_product_;
        array<bool, 52> dead_mask_{};

        bool fillIndicesAfterAdvance(size_t from_player);
        bool rebuildData();
    };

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

    static bool handUsesDeadCard(const Hand& hand, array<bool, 52>& dead_mask);
    static bool areHandsDisjoint(const vector<Hand>& hands);
};
