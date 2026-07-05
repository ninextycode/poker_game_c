#pragma once

#include "hand_data/hand.h"
#include "solver/misc_utils/live_players_idx.h"
#include "solver/round_cards/cube_indexing.h"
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
        cube_indexing_(make_shared<CubeIndexing>()),
        dead_cards_(),
        probabilities_()
    {}

private:
    shared_ptr<CubeIndexing> cube_indexing_;

    // mutable data
    vector<uint8_t> dead_cards_;
    xt::xarray<double> probabilities_;

    // TODO(sparse): replace the dense `probabilities_` cube with a sparse COO store.
    // The dense cube is has "product, for each i, nHandsInRange(i)" cells, 
    // a lot of which can be dead (collisions between players, plus dead-card cells)
    // and dead cell ratio grows as the number of players increase.
    // We already hold the support: `cube_indexing_->aliveDataIdxs()` is the list of
    // valid (non-colliding) deals. So store one double per valid deal, as a COO sparse format:
    // COO = coodrinate list
    //     vector<double> support_probs_;   // aligned 1:1 with aliveDataIdxs()
    //                                      // support_probs_[i] <-> coords aliveDataIdxs()[i]
    //
    // None of our operations need strided dense storage; each is an O(support) loop:
    //   - scan / renormalize / getDeckProbabilities / getHandRangeData(): iterate support.
    //   - getProbability(hands): point read -> side index unordered_map<flat_idx, pos>
    //     (flat from handsToDataIndex), or keep support sorted by flat_idx + binary search.
    //   - updateGivenAction(p, like): for each i: support_probs_[i] *= like[coords[i][p]].
    //   - updateGivenDeadCard(card): drop entries whose hand on some axis holds card
    //     (compacts the support -> it shrinks as cards die, unlike the dense cube).
    //   - getProbabilities(p): out(nHands[p]); for each i: out[coords[i][p]] += prob.
    //   - getHandRangeData(subset): group-by projected coords into
    //     unordered_map<projected_coords, double> (group-by also does the dedup).
    //   - sampleHelper: prefix-sum support_probs_ + binary search; coords = aliveDataIdxs()[i].
    //
    // Why COO (not hashmap-as-store / CSR / nested tree): dominant pattern is full scans
    // and arbitrary-subset reductions -> a contiguous vector<double> is cache-friendly and
    // handles any axis subset; reserve hashing only for the small point-query side index.
    // Payoff scales with the dead-cell fraction (see CubeIndexing collision log): marginal
    // for 2 players, large for 3+. Leaving dense for now.

    void renormalize();
};