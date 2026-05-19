#pragma once

#include "hand_data/hand.h"
#include "solver/misc_utils/live_players_idx.h"
#include "solver/round_cards/hand_range.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <xtensor/containers/xarray.hpp>
#include <vector>

using namespace std;

/// Joint distribution over full deals: P(h1,..,hn) ∝ ∏ᵢ wᵢ(hᵢ), restricted to disjoint
/// hands and excluding dead cards; normalized to sum 1 (empty if no valid deal).
using JointProbabilityMap = unordered_map<vector<Hand>, double, HandVectorHash>;

JointProbabilityMap getJointProbability(
    const vector<HandRange>& ranges,
    const vector<uint8_t>& dead_cards = {}
);

JointProbabilityMap getJointProbability(
    const vector<const HandRange*>& ranges,
    const vector<uint8_t>& dead_cards = {}
);

/** Number of disjoint joint outcomes with positive weight (same support as `getJointProbability`). */
uint64_t countJointSupport(
    const vector<HandRange>& ranges,
    const vector<uint8_t>& dead_cards = {}
);

uint64_t countJointSupport(
    const vector<const HandRange*>& ranges,
    const vector<uint8_t>& dead_cards = {}
);

class JointHandRange {
    struct Meta {
        LivePlayersIdx alive_players_idx_;
        vector<array<uint16_t, 1326>> hand_to_data_idx_;
        vector<vector<Hand>> data_idx_to_hand_;
        vector<size_t> n_hands_in_range_;
        vector<vector<size_t>> alive_data_idxs_;
    };

public:    
    JointHandRange(
        const vector<optional<HandRange>>& ranges,
        vector<uint8_t> dead_cards = {}
    );
    ~JointHandRange() = default;

    // Helper function for sampling a hand from the joint hand range.
    // convert uniform_01_sample to the joint hand sample 
    vector<Hand> sampleHelper(double uniform_01_sample) const;

    // get the hands and probabilities for a given player
    // probability can be 0 due to dead cards
    const vector<Hand>& getPlayerHands(int player_idx) const;
    vector<double> getPlayerHandProbabilities(int player_idx) const;

    double getProbability(const vector<Hand>& hands) const;

    void updateGivenAction(
        int player_idx,
        const vector<double>& p_of_action_given_hand
    );

    void updateGivenDeadCard(uint8_t card_idx);

    // get the probabilities of the next deck card
    // given the ranges and the dead cards
    array<double, 52> getDeckProbabilities() const;
    
    struct HandRangeData {
        vector<int> player_idxs;
        vector<vector<Hand>> joint_hands;
        vector<double> probabilities;
    };

    HandRangeData getHandRangeData(
        vector<int> player_idxs
    ) const;

    HandRangeData getHandRangeData() const;

    JointHandRange() :
        meta_(make_shared<Meta>()),
        dead_cards_(),
        probabilities_()
    {}

private:
    static constexpr uint16_t k_invalid_u16 = numeric_limits<uint16_t>::max();

    shared_ptr<Meta> meta_;

    // mutable data
    // TODO use only one store for the dead cards
    // array<bool, 52> alive_cards_mask_;
    vector<uint8_t> dead_cards_;

    xt::xarray<double> probabilities_;

    vector<size_t> handsToDataIndex(const vector<Hand>& hands) const;
    void renormalize();
};