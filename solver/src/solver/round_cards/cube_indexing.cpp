#include "solver/round_cards/cube_indexing.h"

#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace std;


// ============================================================================
// JointIndexIterator
// ============================================================================

JointIndexIterator::JointIndexIterator(
    const vector<vector<Hand>>& player_hands,
    const vector<uint8_t>& dead_cards
) :
    player_hands_(player_hands),
    dead_mask_()
{
    dead_mask_.fill(false);
    for (uint8_t c : dead_cards) { dead_mask_[c] = true; }

    const size_t n = player_hands_.size();
    current_player_hands_idxs_.assign(n, 0);
    if (n == 0) { return; }

    for (size_t d = 0; d < player_hands_[0].size(); ++d) {
        current_player_hands_idxs_[0] = d;
        if (fillFrom(1)) { has_value_ = true; break; }
    }
}

vector<vector<Hand>> JointIndexIterator::toVector(
    JointIndexIterator& it
) {
    vector<vector<Hand>> hands;
    for (; it.hasValue(); it.advance()) {
        hands.push_back(it.getHands());
    }
    return hands;
}

bool JointIndexIterator::hasValue() const { return has_value_; }

const vector<size_t>& JointIndexIterator::getIndices() const { return current_player_hands_idxs_; }

vector<Hand> JointIndexIterator::getHands() const {
    vector<Hand> hands;
    for (size_t p = 0; p < current_player_hands_idxs_.size(); ++p) {
        hands.push_back(player_hands_[p][current_player_hands_idxs_[p]]);
    }
    return hands;
}

bool JointIndexIterator::advance() {
    if (!has_value_) { return false; }

    const size_t n = player_hands_.size();
    for (int p = int(n) - 1; p >= 0; --p) {
        const uint64_t used_by_players_before = partialCurrentJointHandsMask(size_t(p));
        for (size_t d = current_player_hands_idxs_[p] + 1; d < player_hands_[p].size(); ++d) {
            const Hand& h = player_hands_[p][d];
            if (dead_mask_[h[0]] || dead_mask_[h[1]]) { continue; }
            const uint64_t b0 = uint64_t{1} << h[0];
            const uint64_t b1 = uint64_t{1} << h[1];
            if (
                (used_by_players_before & b0) != uint64_t{}
                || (used_by_players_before & b1) != uint64_t{}
            ) {
                continue;
            }

            current_player_hands_idxs_[p] = d;
            if (fillFrom(size_t(p) + 1)) { return true; }
        }
    }

    has_value_ = false;
    return false;
}

uint64_t JointIndexIterator::partialCurrentJointHandsMask(size_t before_player) const {
    uint64_t used = 0;
    for (size_t p = 0; p < before_player; ++p) {
        const Hand& h = player_hands_[p][current_player_hands_idxs_[p]];
        used |= (uint64_t{1} << h[0]) | (uint64_t{1} << h[1]);
    }
    return used;
}

bool JointIndexIterator::fillFrom(size_t from_player) {
    const size_t n = player_hands_.size();
    uint64_t used_by_players_before = partialCurrentJointHandsMask(from_player);

    for (size_t i = from_player; i < n; ++i) {
        bool placed = false;
        for (size_t d = 0; d < player_hands_[i].size(); ++d) {
            const Hand& h = player_hands_[i][d];
            if (dead_mask_[h[0]] || dead_mask_[h[1]]) { continue; }
            const uint64_t b0 = uint64_t{1} << h[0];
            const uint64_t b1 = uint64_t{1} << h[1];
            if (
                (used_by_players_before & b0) != uint64_t{}
                || (used_by_players_before & b1) != uint64_t{}
            ) { continue; }

            current_player_hands_idxs_[i] = d;
            used_by_players_before |= b0 | b1;
            placed = true;
            break;
        }
        if (!placed) { return false; }
    }
    return true;
}

// ============================================================================
// CubeIndexing 
// ============================================================================


CubeIndexing::CubeIndexing(
    const vector<optional<HandRange>>& ranges,
    const vector<uint8_t>& dead_cards
) {
    if (ranges.empty()) {
        throw invalid_argument("CubeIndexing: empty ranges");
    }

    // nullopt entries are folded (dead) players; the rest become the cube axes.
    vector<int> dead_players;
    for (size_t p = 0; p < ranges.size(); ++p) {
        if (!ranges[p].has_value()) {
            dead_players.push_back(int(p));
        }
    }

    alive_players_idx_ = LivePlayersIdx(ranges.size(), dead_players);

    n_hands_in_range_.resize(alive_players_idx_.nAlive());
    hand_to_data_idx_.resize(alive_players_idx_.nAlive());
    data_idx_to_hand_.resize(alive_players_idx_.nAlive());

    // For each alive player, compress the 1326 possible hands down to a compact
    // "data index" space holding only the hands that are alive for this player --
    // i.e. positive weight AND not using a dead card -- keeping both directions
    // of the mapping:
    //   hand_to_data_idx_: 1326-index -> data index (k_invalid_u16 if unsupported)
    //   data_idx_to_hand_: data index -> Hand
    // Note: dead cards are excluded per-axis here, but the cube still contains
    // cells where two players pick hands that share a card
    // First, iterate over players
    for (size_t ap_i = 0; ap_i < alive_players_idx_.nAlive(); ++ap_i) {
        int player_idx = alive_players_idx_.alivePlayers()[ap_i];
        array<uint16_t, 1326>& map_1326_to_data = hand_to_data_idx_[ap_i];
        vector<Hand>& data_to_hand = data_idx_to_hand_[ap_i];

        map_1326_to_data.fill(k_invalid_u16);

        array<bool, 1326> alive_mask = ranges[player_idx]->getAliveHandsMask(dead_cards);

        // Then, iterate over possible 1326 hands
        for (size_t ix = 0; ix < 1326; ++ix) {
            if (!alive_mask[ix]) { continue; }
            const uint16_t data_idx = data_to_hand.size();
            map_1326_to_data[ix] = data_idx;
            Hand h = Hand::from1326Index(ix);
            data_to_hand.push_back(h);
        }

        n_hands_in_range_[ap_i] = data_to_hand.size();

        if (n_hands_in_range_[ap_i] == 0) {
            throw logic_error(
                "CubeIndexing: player " + to_string(player_idx) + " axis is empty"
            );
        }
    }

    // Caclulate total cube size
    // Every axis must be non-empty and the full joint cube must fit in size_t.
    cube_size_ = 1;
    for (size_t ap_i = 0; ap_i < alive_players_idx_.nAlive(); ++ap_i) {
        if (n_hands_in_range_[ap_i] == 0) {
            throw logic_error("CubeIndexing: zero dimension");
        }
        if (cube_size_ > numeric_limits<size_t>::max() / n_hands_in_range_[ap_i]) {
            throw overflow_error("CubeIndexing: joint space too large");
        }
        cube_size_ *= n_hands_in_range_[ap_i];
    }

    // Inter-player collisions are filtered out by the joint-support enumeration below.
    // Precompute the joint support: every deal with one hand per alive player and
    // no shared cards. Each axis is already dead-card-free, but distinct axes can
    // still pick hands that collide (share a card), so we enumerate the disjoint
    // combinations here as tuples of per-player data indices. 
    // dead_cards is passed as a defensive, since per-axis support already excludes them
    JointIndexIterator it(data_idx_to_hand_, dead_cards);
    while (it.hasValue()) {
        alive_data_idxs_.push_back(it.getIndices());
        it.advance();
    }

    const size_t collision_cells = cube_size_ - alive_data_idxs_.size();
    const double collision_pct = 100.0 * double(collision_cells) / double(cube_size_);
    // cout << "CubeIndexing: " << collision_cells << " / " << cube_size_
    //      << " cube cells are between-hand collisions (" << collision_pct << "%)"
    //      << endl;
}

vector<size_t> CubeIndexing::handsToDataIndex(const vector<Hand>& hands) const {
    vector<size_t> data_idxs;
    for (size_t p = 0; p < alive_players_idx_.nAlive(); ++p) {
        const size_t ix1326 = Hand::to1326Index(hands[p]);
        const uint16_t data_idx = hand_to_data_idx_[p][ix1326];
        if (data_idx == k_invalid_u16) { return {}; }
        data_idxs.push_back(data_idx);
    }
    return data_idxs;
}

vector<size_t> CubeIndexing::flatToCoords(size_t flat) const {
    return generalFlatToCoords(flat, n_hands_in_range_);
}

vector<size_t> CubeIndexing::flatToCoords(size_t flat, const vector<int>& player_idxs) const {
    vector<size_t> shape;
    for (int player_idx : player_idxs) {
        shape.push_back(n_hands_in_range_[alive_players_idx_.aIdx(player_idx)]);
    }
    
    return generalFlatToCoords(flat, shape);
}

vector<size_t> CubeIndexing::generalFlatToCoords(
    size_t flat,
    const vector<size_t>& shape
) {
    vector<size_t> coords(shape.size());
    // Row-major: rightmost axis varies fastest.
    for (size_t p = shape.size(); p-- > 0; ) {
        coords[p] = flat % shape[p];
        flat /= shape[p];
    }
    return coords;
}

const vector<Hand>& CubeIndexing::getPlayerHands(int player_idx) const {
    return data_idx_to_hand_[alive_players_idx_.aIdx(player_idx)];
}

vector<Hand> CubeIndexing::cubeCoordsToJointHands(const vector<size_t>& coords) const {
    vector<Hand> hands;
    hands.reserve(alive_players_idx_.nAlive());
    for (size_t ap_i = 0; ap_i < alive_players_idx_.nAlive(); ++ap_i) {
        hands.push_back(data_idx_to_hand_[ap_i][coords[ap_i]]);
    }
    return hands;
}

vector<Hand> CubeIndexing::cubeCoordsToJointHands(
    const vector<size_t>& coords,
    const vector<int>& player_idxs
) const {
    vector<Hand> hands;
    hands.reserve(player_idxs.size());
    for (size_t axis = 0; axis < player_idxs.size(); ++axis) {
        const size_t pl_alive_idx = alive_players_idx_.aIdx(player_idxs[axis]);
        hands.push_back(data_idx_to_hand_[pl_alive_idx][coords[axis]]);
    }
    return hands;
}
