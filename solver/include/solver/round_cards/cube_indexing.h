#pragma once

#include "hand_data/hand.h"
#include "solver/misc_utils/live_players_idx.h"
#include "solver/round_cards/hand_range.h"
#include <array>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <vector>

using namespace std;


// Cube indexing is a mapping from hands to an index in a cube
// Where each axis is a player's hand
// It can be used to index a cube of probabilities
// Or a cube of equities

class CubeIndexing {
public:
    CubeIndexing() = default;

    // Build the index structure from per-player ranges. nullopt entries are folded
    // out (dead players); each alive player's support is the hands with positive
    // weight. 
    // dead_cards are excluded from the enumerated joint support, alive_data_idxs_
    // but not from the axes
    CubeIndexing(
        const vector<optional<HandRange>>& ranges,
        const vector<uint8_t>& dead_cards = {}
    );

    // --- accessors ---

    // Alive/dead player bookkeeping (seat <-> alive-index conversions).
    const LivePlayersIdx& alivePlayersIdx() const { return alive_players_idx_; }

    // Number of supported hands on each alive-player axis (the cube shape).
    const vector<size_t>& nHandsInRange() const { return n_hands_in_range_; }
    // Axis length for a single alive player.
    size_t nHandsInRange(size_t alive_idx) const { return n_hands_in_range_[alive_idx]; }

    // Per-alive-player mapping: data index -> Hand.
    const vector<vector<Hand>>& dataIdxToHand() const { return data_idx_to_hand_; }
    // All hands (data index -> Hand) for a single alive player.
    const vector<Hand>& dataIdxToHand(size_t alive_idx) const {
        return data_idx_to_hand_[alive_idx];
    }
    // A single hand at (alive player, data index).
    const Hand& dataIdxToHand(size_t alive_idx, size_t data_idx) const {
        return data_idx_to_hand_[alive_idx][data_idx];
    }

    // Disjoint joint support: every valid deal as a tuple of per-player data indices.
    const vector<vector<size_t>>& aliveDataIdxs() const { return alive_data_idxs_; }

    // Total number of cells in the theoretical cube (product of nHandsInRange()).
    size_t cubeSize() const { return cube_size_; }

    // --- index operations ---

    vector<size_t> handsToDataIndex(const vector<Hand>& hands) const;
    const vector<Hand>& getPlayerHands(int player_idx) const;

    // Map coordinates over alive players (one data index per axis) back to the joint hands
    vector<Hand> cubeCoordsToJointHands(const vector<size_t>& coords) const;
    // Map coordinates over selected players (one data index per axis) back to the joint hands
    vector<Hand> cubeCoordsToJointHands(
        const vector<size_t>& coords, const vector<int>& player_idxs
    ) const;

    // Row-major: flat linear offset -> coordinate vector over the full cube (n_hands_in_range_).
    vector<size_t> flatToCoords(size_t flat) const;

    // Row-major: flat linear offset -> coordinate vector for a marginalized sub-cube
    // where player_idxs are the players of the remaining axes
    vector<size_t> flatToCoords(size_t flat, const vector<int>& player_idxs) const;

    // Row-major: flat linear offset -> coordinate vector for an arbitrary cube
    static vector<size_t> generalFlatToCoords(
        size_t flat, const vector<size_t>& shape
    );

private:
    static constexpr uint16_t k_invalid_u16 = numeric_limits<uint16_t>::max();

    LivePlayersIdx alive_players_idx_;
    // outer verctor is indexed by alive player index
    // inner array is indexed by 1326 possible hands of the i-th player
    vector<array<uint16_t, 1326>> hand_to_data_idx_;

    // outer verctor is indexed by alive player index
    // inner vector is indexed by data index / player's axis index
    vector<vector<Hand>> data_idx_to_hand_;
    vector<size_t> n_hands_in_range_; 

    // outer verctor is all possible joint deals
    // inner vector is the n-dimensional index of the joint deal
    // where each index corresponds to a hand through data_idx_to_hand_ 
    vector<vector<size_t>> alive_data_idxs_;
    size_t cube_size_ = 0;
};


// Index-only counterpart of IterateJointHands (joint_hand_range.cpp): enumerates
// every non-intersecting joint deal over the cube's per-player support, yielding tuples of
// per-player data indices. No weights / probabilities are involved.
class JointIndexIterator {
public:
    JointIndexIterator(
        const vector<vector<Hand>>& player_hands,
        span<const uint8_t> dead_cards
    );

    static vector<vector<Hand>> toVector(
        JointIndexIterator& it
    );

    JointIndexIterator(const JointIndexIterator& other) = default;

    bool hasValue() const;

    // The current joint deal as per-player data indices (one entry per player).
    const vector<size_t>& getIndices() const;

    // The current joint deal as hands (one entry per player).
    vector<Hand> getHands() const;

    bool advance();

private:
    // note - this is a reference, not a copy, may be dangerous
    const vector<vector<Hand>>& player_hands_;
    array<bool, 52> dead_mask_{};
    vector<size_t> current_player_hands_idxs_;
    bool has_value_ = false;

    // returns a mask of the cards used by the joint hands
    // pointed to by the current iterator (idx_ values),
    // but only the players before the given player
    uint64_t partialCurrentJointHandsMask(size_t before_player) const;

    // Greedily assign the smallest valid data index to players [from_player, n).
    bool fillFrom(size_t from_player);
};
