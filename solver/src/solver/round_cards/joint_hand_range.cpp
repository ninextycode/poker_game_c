#include "solver/round_cards/joint_hand_range.h"
#include "xtensor/generators/xbuilder.hpp"

#include <cstdint>
#include <xtensor/containers/xadapt.hpp>
#include <xtensor/core/xnoalias.hpp>
#include <xtensor/views/xstrided_view.hpp>
#include <xtensor/views/xdynamic_view.hpp>
#include <array>
#include <optional>
#include <stdexcept>

using namespace std;

namespace {

class IterateJointHands {
public:
    IterateJointHands(const vector<const HandRange*>& ranges, const vector<uint8_t>& dead_cards);
    vector<Hand> getHands() const;
    double getWeightProduct() const;
    bool advance();
    bool hasValue() const;

private:
    const vector<const HandRange*>& ranges_;

    vector<size_t> individual_range_indices_;
    optional<vector<Hand>> hands_;
    optional<double> weight_product_;
    array<bool, 52> dead_mask_{};

    bool fillIndicesAfterAdvance(size_t from_player);
    bool rebuildData();
};

IterateJointHands::IterateJointHands(
    const vector<const HandRange*>& ranges,
    const vector<uint8_t>& dead_cards
) :
    ranges_(ranges),
    dead_mask_()
{
    dead_mask_.fill(false);
    for (uint8_t c : dead_cards) { dead_mask_[c] = true; }

    const size_t n = ranges_.size();
    if (n == 0) {
        throw logic_error("IterateJointHands: no ranges");
    }

    individual_range_indices_.assign(n, 0);
    bool found = false;
    for (size_t j = 0; j < 1326; ++j) {
        individual_range_indices_[0] = j;
        if (fillIndicesAfterAdvance(1)) {
            found = true;
            break;
        }
    }

    if (!found) {
        throw logic_error("IterateJointHands: could not find an inital index");
    }
}

vector<Hand> IterateJointHands::getHands() const {
    if (!hasValue()) {
        throw logic_error("IterateJointHands::getHands: no value");
    }
    return *hands_;
}

double IterateJointHands::getWeightProduct() const {
    if (!hasValue()) {
        throw logic_error("IterateJointHands::getWeightProduct: no value");
    }
    return *weight_product_;
}

bool IterateJointHands::hasValue() const {
    return hands_.has_value() && weight_product_.has_value();
}

bool IterateJointHands::advance() {
    if (!hasValue()) { return false; }

    const size_t n = ranges_.size();
    for (int p = int(n) - 1; p >= 0; --p) {
        uint64_t used = 0;
        for (int i = 0; i < p; ++i) {
            const Hand h = Hand::from1326Index(individual_range_indices_[i]);
            used |= (uint64_t{1} << h[0]) | (uint64_t{1} << h[1]);
        }

        for (size_t j = individual_range_indices_[p] + 1; j < 1326; ++j) {
            const double w = ranges_[p]->getWeightByIndex(j);
            if (w <= 0.0) { continue; }
            const Hand h = Hand::from1326Index(j);

            if (dead_mask_[h[0]] || dead_mask_[h[1]]) { continue; }

            const uint64_t b0 = uint64_t{1} << h[0];
            const uint64_t b1 = uint64_t{1} << h[1];
            if ((used & b0) != uint64_t{} || (used & b1) != uint64_t{}) {
                continue;
            }

            individual_range_indices_[p] = j;

            if (fillIndicesAfterAdvance(p + 1)) {
                return true;
            }
        }
    }

    hands_.reset();
    weight_product_.reset();
    return false;
}

bool IterateJointHands::fillIndicesAfterAdvance(size_t from_player) {
    const size_t n = ranges_.size();
    uint64_t used = 0;
    // players before from_player already have hands assigned
    // so we need to add their hole cards to the used mask
    for (size_t p = 0; p < from_player; ++p) {
        const Hand h = Hand::from1326Index(individual_range_indices_[p]);
        used |= (uint64_t{1} << h[0]) | (uint64_t{1} << h[1]);
    }

    for (size_t i = from_player; i < n; ++i) {
        bool placed = false;
        for (size_t j = 0; j < 1326; ++j) {
            const double w = ranges_[i]->getWeightByIndex(j);
            if (w <= 0.0) { continue; }
            const Hand h = Hand::from1326Index(j);
            if (dead_mask_[h[0]] || dead_mask_[h[1]]) { continue; }

            const uint64_t b0 = uint64_t{1} << h[0];
            const uint64_t b1 = uint64_t{1} << h[1];
            if (
                (used & b0) != uint64_t{}
                || (used & b1) != uint64_t{}
            ) {
                continue;
            }

            individual_range_indices_[i] = j;
            placed = true;
            used |= b0 | b1;
            break;
        }

        if (!placed) { return false; }
    }

    return rebuildData();
}

bool IterateJointHands::rebuildData() {
    double prod = 1.0;
    vector<Hand> hs;
    hs.reserve(individual_range_indices_.size());
    for (size_t i = 0; i < individual_range_indices_.size(); ++i) {
        const size_t ix = individual_range_indices_[i];
        double w = ranges_[i]->getWeightByIndex(ix);
        if (w <= 0.0) { return false; }
        Hand h = Hand::from1326Index(ix);
        if (dead_mask_[h[0]] || dead_mask_[h[1]]) { return false; }
        prod *= w;
        hs.push_back(h);
    }
    hands_ = std::move(hs);
    weight_product_ = prod;
    return true;
}

} // namespace

JointProbabilityMap getJointProbability(
    const vector<HandRange>& ranges,
    const vector<uint8_t>& dead_cards
) {
    vector<const HandRange*> ptrs;
    for (const auto& r : ranges) {
        ptrs.push_back(&r);
    }
    return getJointProbability(ptrs, dead_cards);
}

JointProbabilityMap getJointProbability(
    const vector<const HandRange*>& ranges,
    const vector<uint8_t>& dead_cards
) {
    JointProbabilityMap raw;
    if (ranges.empty()) {
        return raw;
    }
    IterateJointHands it(ranges, dead_cards);
    while (it.hasValue()) {
        raw[it.getHands()] += it.getWeightProduct();
        it.advance();
    }

    double sum = 0.0;
    for (const auto& entry : raw) {
        sum += entry.second;
    }
    if (sum <= 0.0) {
        throw logic_error("getJointProbability: zero weight");
    }

    for (auto& entry : raw) {
        entry.second /= sum;
    }
    return raw;
}

uint64_t countJointSupport(
    const vector<HandRange>& ranges,
    const vector<uint8_t>& dead_cards
) {
    vector<const HandRange*> ptrs;
    for (const auto& r : ranges) {
        ptrs.push_back(&r);
    }
    return countJointSupport(ptrs, dead_cards);
}

uint64_t countJointSupport(const vector<const HandRange*>& ranges, const vector<uint8_t>& dead_cards) {
    if (ranges.empty()) {
        return 0;
    }
    try {
        IterateJointHands it(ranges, dead_cards);
        uint64_t n = 0;
        while (it.hasValue()) {
            ++n;
            if (!it.advance()) {
                break;
            }
        }
        return n;
    } catch (const logic_error&) {
        return 0;
    }
}

void JointHandRange::renormalize() {
    double sum = xt::sum(probabilities_)();
    if (sum > 0.0) {
        xt::noalias(probabilities_) = probabilities_ / sum;
    } else {
        throw logic_error("JointHandRange: joint distribution weights do not sum to positive");
    }
}


JointHandRange::JointHandRange(
    const vector<optional<HandRange>>& ranges,
    vector<uint8_t> dead_cards
) :
    cube_indexing_(make_shared<CubeIndexing>(ranges, dead_cards)),
    dead_cards_(std::move(dead_cards)),
    probabilities_()
{
    // CubeIndexing owns the index structure (alive players, per-player support
    // maps, and the joint support). Here we only fill the probability cube.
    const LivePlayersIdx& alive_players_idx = cube_indexing_->alivePlayersIdx();

    probabilities_ = xt::zeros<double>(cube_indexing_->nHandsInRange());

    // Build the joint distribution over the support - alive deals
    // each enumerated joint support cell gets the product of its per-player hand
    // weights, taken directly from the ranges. We normalize to sum=1 afterwards.
    // Iterate over the joint support
    for (const vector<size_t>& data_idxs : cube_indexing_->aliveDataIdxs()) {
        double weight_product = 1.0;
        // for each n-dimentional index, iterate over the corresponding players
        for (size_t ap_i = 0; ap_i < alive_players_idx.nAlive(); ++ap_i) {
            int player_idx = alive_players_idx.sIdx(ap_i);
            const Hand& h = cube_indexing_->dataIdxToHand(ap_i, data_idxs[ap_i]);
            weight_product *= ranges[player_idx]->getWeightByIndex(Hand::to1326Index(h));
        }
        probabilities_[data_idxs] = weight_product;
    }

    // weights are not normalized yet, normalize them now
    renormalize();
}

double JointHandRange::getProbability(const vector<Hand>& hands) const {
    if (hands.size() != cube_indexing_->alivePlayersIdx().nAlive()) {
        throw invalid_argument("JointHandRange::getProbability: wrong number of hands");
    }

    vector<size_t> data_idxs = cube_indexing_->handsToDataIndex(hands);
    if (data_idxs.empty()) { return 0.0; }

    return probabilities_[data_idxs];
}

vector<Hand> JointHandRange::sampleHelper(double uniform_01_sample) const {
    if (!(uniform_01_sample >= 0.0 && uniform_01_sample <= 1.0)) {
        throw invalid_argument("JointHandRange::sampleHelper: sample not in [0,1]");
    }

    const double target = uniform_01_sample;
    double accumulated = 0.0;
    size_t chosen_flat_idx = probabilities_.size() - 1;
    for (size_t i = 0; i < probabilities_.size(); ++i) {
        const double p = probabilities_.flat(i);
        if (p == 0.0) { continue; }
        accumulated += p;
        if (accumulated >= target) {
            chosen_flat_idx = i;
            break;
        }
    }

    const vector<size_t> data_idxs = cube_indexing_->flatToCoords(chosen_flat_idx);
    return cube_indexing_->cubeCoordsToJointHands(data_idxs);
}

const vector<Hand>& JointHandRange::getPlayerHands(int player_idx) const {
    return cube_indexing_->getPlayerHands(player_idx);
}

vector<double> JointHandRange::getPlayerHandProbabilities(int player_idx) const {
    // sum over all axes except the player index
    size_t alive_player_index = cube_indexing_->alivePlayersIdx().aIdx(player_idx);
    vector<size_t> axes_to_marginalize;
    for (size_t i = 0; i < cube_indexing_->alivePlayersIdx().nAlive(); ++i) {
        if (i != alive_player_index) {
            axes_to_marginalize.push_back(i);
        }
    }
    auto probabilities_sum = xt::sum(probabilities_, axes_to_marginalize);
    
    vector<double> probabilities;
    for (size_t i = 0; i < probabilities_sum.size(); ++i) {
        probabilities.push_back(probabilities_sum[i]);
    }
    return probabilities;
}


void JointHandRange::updateGivenAction(
    int player_idx,
    const vector<double>& p_of_action_given_hand
) {
    if (player_idx >= cube_indexing_->alivePlayersIdx().nPlayers()) {
        throw invalid_argument("JointHandRange::updateGivenAction: player_idx out of range");
    }

    int ap_i = cube_indexing_->alivePlayersIdx().aIdx(player_idx);
    if (cube_indexing_->nHandsInRange(ap_i) != p_of_action_given_hand.size()) {
        throw invalid_argument("JointHandRange::updateGivenAction: size mismatch");
    }

    // P(h | action) ∝ P(h) * P(action | h_p): scale every hyperplane that fixes player p's hand
    // broadcast likelihood (reshape 1D → (1,…,dims[p],…,1)) so we can multiply in a single operation.
    
    // convert vector to 1D xarray
    xt::xarray<double> likelihood_1d = xt::adapt(
        p_of_action_given_hand, {cube_indexing_->nHandsInRange(ap_i)}
    );

    vector<size_t> broadcast_idx(cube_indexing_->alivePlayersIdx().nAlive(), 1);
    broadcast_idx[ap_i] = cube_indexing_->nHandsInRange(ap_i);

    // reshape 1D xarray to xarray with the broadcast dimensions
    // all dimensions are 1 except the player index
    xt::xarray<double> likelihood_bc = xt::reshape_view(likelihood_1d, broadcast_idx);
    
    xt::noalias(probabilities_) = probabilities_ * likelihood_bc;

    renormalize();
}

void JointHandRange::updateGivenDeadCard(uint8_t card_idx) {
    if (card_idx >= 52) {
        throw invalid_argument("JointHandRange::updateGivenDeadCard: card_idx out of range");
    }

    dead_cards_.push_back(card_idx);

    for (size_t pl = 0; pl < cube_indexing_->alivePlayersIdx().nAlive(); ++pl) {
        const vector<Hand>& data_idx_to_hand = cube_indexing_->dataIdxToHand(pl);

        vector<size_t> hands_to_remove;
        for (size_t data_idx = 0; data_idx < data_idx_to_hand.size(); ++data_idx) {
            const Hand& hand = data_idx_to_hand[data_idx];
            if (hand[0] == card_idx || hand[1] == card_idx) {
                hands_to_remove.push_back(data_idx);
            }   
        }

        xt::xdynamic_slice_vector view_idx(probabilities_.dimension(), xt::all());
        view_idx[pl] = xt::keep(hands_to_remove);
        auto view_to_zero = xt::dynamic_view(probabilities_, view_idx);
        view_to_zero = 0.0;
    }

    renormalize();
}

array<double, 52> JointHandRange::getDeckProbabilities() const {
    array<double, 52> deck_probabilities{};
    deck_probabilities.fill(0.0);

    array<bool, 52> alive_cards_mask;
    alive_cards_mask.fill(true);
    for (uint8_t c : dead_cards_) { alive_cards_mask[c] = false; }

    // we consider all possible joint range situations
    // we consider the next deck card distribution for the situation
    // and then we produce a weighted average of the next deck card distributions
    for (const vector<size_t>& data_idxs : cube_indexing_->aliveDataIdxs()) {
        double situation_prob = probabilities_[data_idxs];

        array<bool, 52> situation_alive_mask = alive_cards_mask;
        for (size_t pl = 0; pl < cube_indexing_->alivePlayersIdx().nAlive(); ++pl) {
            const size_t pl_data_idx = data_idxs[pl];
            const vector<Hand>& data_idx_to_hand = cube_indexing_->dataIdxToHand(pl);
            const Hand h = data_idx_to_hand[pl_data_idx];
            situation_alive_mask[h[0]] = false;
            situation_alive_mask[h[1]] = false;
        }

        double remaining = 52.0 - cube_indexing_->alivePlayersIdx().nAlive() * 2.0 - double(dead_cards_.size());
        if (remaining <= 0.0) {
            throw logic_error("JointHandRange::getDeckProbabilities: no remaining cards");
        }

        const double inv_remaining = 1.0 / remaining;
        for (size_t c = 0; c < 52; ++c) {
            if (situation_alive_mask[c]) {
                deck_probabilities[c] += situation_prob * inv_remaining;
            }
        }
    }

    return deck_probabilities;
}


JointHandRange::HandRangeData JointHandRange::getHandRangeData(
    vector<int> player_idxs
) const {
    // TODO if loop over the whole flat data is efficent enough / consider alternatives

    HandRangeData hand_range_data;
    hand_range_data.player_idxs = player_idxs;

    // Convert seats to alive indices; 
    vector<size_t> selected_players_alive_idxs;
    for (int player_idx : player_idxs) {
        selected_players_alive_idxs.push_back(
            cube_indexing_->alivePlayersIdx().aIdx(player_idx)
        );
    }

    // xt::transpose requires a full axis permutation (length == nAlive), with kept
    // axes moved to the front so we can sum over the trailing dimensions.
    const size_t n_axes = cube_indexing_->alivePlayersIdx().nAlive();
    vector<size_t> axis_permutation = selected_players_alive_idxs;
    vector<bool> perm_used(n_axes, false);
    for (size_t ax : selected_players_alive_idxs) {
        perm_used[ax] = true;
    }
    for (size_t i = 0; i < n_axes; ++i) {
        if (!perm_used[i]) {
            axis_permutation.push_back(i);
        }
    }

    auto selected_players_first_view = xt::transpose(probabilities_, axis_permutation);
    // marginalize over the players not in player_idxs
    // create a lower-dimensional xarray with the dimensions of the players in player_idxs
    
    // marginalize over the last dimensions
    vector<size_t> axes_to_marginalize;
    const size_t last_axis_to_keep = selected_players_alive_idxs.size();
    for (size_t i = last_axis_to_keep; i < n_axes; ++i) {
        axes_to_marginalize.push_back(i);
    }

    // the axes correspond to player_idxs
    auto marginalized_probabilities = \
        xt::eval(xt::sum(selected_players_first_view, axes_to_marginalize));
    
    // iterate over flat data, convert flat index to hands, record hands and the probability
    // todo maybe there is a more efficient way to do this, skip sure zero probability hands
    for (size_t flat_i = 0; flat_i < marginalized_probabilities.size(); ++flat_i) {
        double probability = marginalized_probabilities.flat(flat_i);
        // some hands may have probability 0 due to dead cards, filter them here
        if (probability == 0.0) { continue; }

        // flat_i indexes a joint cell over the selected players (player_idxs order)
        const vector<size_t> axis_coords = cube_indexing_->flatToCoords(flat_i, player_idxs);
        vector<Hand> hands = cube_indexing_->cubeCoordsToJointHands(axis_coords, player_idxs);
        hand_range_data.joint_hands.push_back(std::move(hands));
        hand_range_data.probabilities.push_back(probability);
    }

    return hand_range_data;
}


JointHandRange::HandRangeData JointHandRange::getHandRangeData() const {
    // TODO if loop over the whole flat data is efficent enough / consider alternatives
    
    // use all players, no need to marginalize
    HandRangeData hand_range_data;
    const LivePlayersIdx& alive = cube_indexing_->alivePlayersIdx();
    hand_range_data.player_idxs.reserve(alive.nAlive());
    for (size_t alive_i = 0; alive_i < alive.nAlive(); ++alive_i) {
        hand_range_data.player_idxs.push_back(alive.sIdx(alive_i));
    }

    // iterate only over the disjoint joint support (non-colliding deals); this skips
    // all the structurally-zero collision cells of the cube without visiting them.
    for (const vector<size_t>& data_idxs : cube_indexing_->aliveDataIdxs()) {
        double probability = probabilities_[data_idxs];
        // cells can still be zero from mathematical updates
        if (probability == 0.0) { continue; }

        // data_idxs are the per-player axis coords (axes 0..nAlive-1 map to alive players)
        vector<Hand> hands = cube_indexing_->cubeCoordsToJointHands(data_idxs);
        hand_range_data.joint_hands.push_back(std::move(hands));
        hand_range_data.probabilities.push_back(probability);
    }

    return hand_range_data;
}