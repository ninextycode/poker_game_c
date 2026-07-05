#pragma once

#include "hand_data/hand.h"
#include "solver/round_cards/cube_indexing.h"
#include "solver/round_cards/hand_range.h"
#include "solver/round_cards/joint_hand_range.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

using namespace std;

/** Sparse COO joint hand range: one probability per disjoint deal in `aliveDataIdxs()`. */
class JointHandRangeCOO {
public:
    using HandRangeData = JointHandRange::HandRangeData;

    JointHandRangeCOO(
        const vector<optional<HandRange>>& ranges,
        vector<uint8_t> dead_cards = {}
    );

    vector<Hand> sampleHelper(double uniform_01_sample) const;

    const vector<Hand>& getPlayerHands(int player_idx) const;
    vector<double> getPlayerHandProbabilities(int player_idx) const;

    double getProbability(const vector<Hand>& hands) const;

    void updateGivenAction(
        int player_idx,
        const vector<double>& p_of_action_given_hand
    );

    void updateGivenDeadCard(uint8_t card_idx);

    array<double, 52> getDeckProbabilities() const;

    HandRangeData getHandRangeData(vector<int> player_idxs) const;
    HandRangeData getHandRangeData() const;

    size_t supportSize() const { return support_probs_.size(); }

private:
    shared_ptr<CubeIndexing> cube_indexing_;
    vector<uint8_t> dead_cards_;

    // support_coords_[i] aligns 1:1 with support_probs_[i]
    vector<vector<size_t>> support_coords_;
    vector<double> support_probs_;

    // flat cube index -> support_probs_ position (for point lookups)
    unordered_map<size_t, size_t> flat_to_support_pos_;

    void renormalize();
    void rebuildFlatIndex();
    static size_t coordsToFlat(
        const vector<size_t>& coords,
        const vector<size_t>& shape
    );
};
