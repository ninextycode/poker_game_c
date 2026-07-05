#pragma once

#include "hand_data/hand.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>
#include <nlohmann/json.hpp>
#include <filesystem>

using namespace std;

using json = nlohmann::json;

class HandRange {
public:
    static HandRange createUnifromRange();
    static HandRange createRangeFromWeights(const unordered_map<string, double>& weights);
    static HandRange createRangeFromJson(const json& weights);

    bool isUniform() const;

    HandRange() : HandRange(false) {}
    ~HandRange() = default;


    json getWeightsAsJson() const;

    static HandRange deserialize(const filesystem::path& path);
    void serialize(const filesystem::path& path) const;

    void setWeight(uint8_t card1, uint8_t card2, double weight);
    void setWeight(uint8_t rank1, uint8_t rank2, bool suited, double weight);

    double getWeight(const Hand& hand) const;
    double getWeight(uint8_t card1, uint8_t card2) const;
    double getWeight(uint8_t rank1, uint8_t rank2, bool suited) const;

    double getWeightByIndex(size_t index) const;

    static array<Hand, 1326> getHandsByIndices();
    array<double, 1326> getProbabilities(const vector<uint8_t>& dead_cards = {}) const;
    array<bool, 1326> getAliveHandsMask(span<const uint8_t> dead_cards = {}) const;
    array<bool, 1326> getAliveHandsMask(const vector<uint8_t>& dead_cards) const {
        return getAliveHandsMask(span<const uint8_t>(dead_cards));
    }
    vector<Hand> getAliveHands(const vector<uint8_t>& dead_cards = {}) const;

    static constexpr size_t handToIndex(uint8_t card1, uint8_t card2);
    static constexpr size_t handToIndex(const Hand& hand);
    static constexpr Hand indexToHand(size_t index);

private:
    HandRange(bool is_uniform);

    void setWeightsByMap(const unordered_map<string, double>& weights);
    void setWeightsByJson(const json& weights);

    // Single write point for per-hand weights; 
    // throws on attempts to set weights for uniform ranges and
    // on negative weights
    void setWeightByIndex(size_t index, double weight);

    array<size_t, 12> offsuitHandToIndices(uint8_t rank1, uint8_t rank2) const;
    array<size_t, 4> suitedHandToIndices(uint8_t rank1, uint8_t rank2) const;
    array<size_t, 6> pairHandToIndices(uint8_t rank) const;

    template<size_t N>
    double getMeanWeight(const array<size_t, N>& idxs) const {
        if (isUniform()) { return 1.0; }

        double sum = 0.0;
        for (size_t idx : idxs) { sum += probability_weights_->at(idx); }
        return sum / static_cast<double>(idxs.size());
    }

    // nullopt means uniform range
    optional<array<double, 1326>> probability_weights_;
    
    static bool handUsesDeadCard(const Hand& hand, array<bool, 52>& dead_mask);
    static bool areHandsDisjoint(const vector<Hand>& hands);
};

#include "solver/round_cards/hand_range.hpp"
