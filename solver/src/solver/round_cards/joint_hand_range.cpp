#include "solver/round_cards/joint_hand_range.h"
#include "xtensor/generators/xbuilder.hpp"

#include <cstdint>
#include <xtensor/containers/xadapt.hpp>
#include <xtensor/core/xnoalias.hpp>
#include <xtensor/views/xstrided_view.hpp>
#include <xtensor/views/xdynamic_view.hpp>
#include <array>
#include <limits>
#include <optional>
#include <stdexcept>

using namespace std;

namespace {

// Row-major: linear offset → coordinate vector (only for inverse-CDF over linear storage).
vector<size_t> row_major_linear_to_coords(size_t linear, const xt::xarray<double>& a) {
    const auto& strides = a.strides();
    const auto& shape = a.shape();
    vector<size_t> idxs(shape.size());
    for (size_t p = 0; p < shape.size(); ++p) {
        idxs[p] = (linear / size_t(strides[p])) % size_t(shape[p]);
    }
    return idxs;
}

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
    meta_(make_shared<Meta>()),
    dead_cards_(std::move(dead_cards)),
    probabilities_()
{
    vector<int> dead_players;
    for (size_t p = 0; p < ranges.size(); ++p) {
        if (!ranges[p].has_value()) { 
            dead_players.push_back(p);
        }
    }

    meta_->alive_players_idx_ = LivePlayersIdx(ranges.size(), dead_players);

    if (ranges.empty()) {
        throw invalid_argument("JointHandRange: empty ranges");
    }

    meta_->n_hands_in_range_.resize(meta_->alive_players_idx_.nAlive());
    meta_->hand_to_data_idx_.resize(meta_->alive_players_idx_.nAlive());
    meta_->data_idx_to_hand_.resize(meta_->alive_players_idx_.nAlive());
    
    for (size_t ap_i = 0; ap_i < meta_->alive_players_idx_.nAlive(); ++ap_i) {
        int player_idx = meta_->alive_players_idx_.alivePlayers()[ap_i];
        array<uint16_t, 1326>& map_1326_to_data = meta_->hand_to_data_idx_[ap_i];
        vector<Hand>& data_to_hand = meta_->data_idx_to_hand_[ap_i];

        map_1326_to_data.fill(k_invalid_u16);

        array<double, 1326> range_prob = ranges[player_idx]->getProbabilities();

        for (size_t ix = 0; ix < 1326; ++ix) {
            if (range_prob[ix] <= 0.0) { continue; }
            const uint16_t data_idx = data_to_hand.size();
            map_1326_to_data[ix] = data_idx;
            Hand h = Hand::from1326Index(ix);
            data_to_hand.push_back(h);
        }

        meta_->n_hands_in_range_[ap_i] = data_to_hand.size();
    }

    size_t total = 1;
    for (size_t ap_i = 0; ap_i < meta_->alive_players_idx_.nAlive(); ++ap_i) {
        if (meta_->n_hands_in_range_[ap_i] == 0) {
            throw logic_error("JointHandRange: zero dimension");
        }
        if (total > numeric_limits<size_t>::max() / meta_->n_hands_in_range_[ap_i]) {
            throw overflow_error("JointHandRange: joint space too large");
        }
        total *= meta_->n_hands_in_range_[ap_i];
    }

    // initialise the main data object
    probabilities_ = xt::zeros<double>(meta_->n_hands_in_range_);

    // Build the joint distribution over *compatible* hands (no shared cards),
    // proportional to the product of per-player hand weights.
    // getJointProbability already normalizes to sum=1.
    vector<const HandRange*> alive_ranges;
    for (size_t ap_i = 0; ap_i < meta_->alive_players_idx_.nAlive(); ++ap_i) {
        int player_idx = meta_->alive_players_idx_.alivePlayers()[ap_i];
        alive_ranges.push_back(&(ranges[player_idx].value()));
    }
    const auto jp_map = getJointProbability(alive_ranges, dead_cards_);

    for (const auto& [hands, p_joint] : jp_map) {
        vector<size_t> data_idxs = handsToDataIndex(hands);
        if (data_idxs.empty()) {
            throw logic_error("JointHandRange: joint map returned invalid index");
        }
        meta_->alive_data_idxs_.push_back(data_idxs);
        probabilities_[data_idxs] = p_joint;
    }
    // getJointProbability already normalizes to sum=1, so no need to renormalize
}

double JointHandRange::getProbability(const vector<Hand>& hands) const {
    if (hands.size() != meta_->alive_players_idx_.nAlive()) {
        throw invalid_argument("JointHandRange::getProbability: wrong number of hands");
    }

    vector<size_t> data_idxs = handsToDataIndex(hands);
    if (data_idxs.empty()) { return 0.0; }

    return probabilities_[data_idxs];
}

vector<size_t> JointHandRange::handsToDataIndex(const vector<Hand>& hands) const {
    vector<size_t> data_idxs;
    for (size_t p = 0; p < meta_->alive_players_idx_.nAlive(); ++p) {
        const size_t ix1326 = Hand::to1326Index(hands[p]);
        const uint16_t data_idx = meta_->hand_to_data_idx_[p][ix1326];
        if (data_idx == k_invalid_u16) { return {}; }
        data_idxs.push_back(data_idx);
    }
    return data_idxs;
}

vector<Hand> JointHandRange::sampleHelper(double uniform_01_sample) const {
    if (!(uniform_01_sample >= 0.0 && uniform_01_sample <= 1.0)) {
        throw invalid_argument("JointHandRange::sampleHelper: sample not in [0,1]");
    }

    const double target = uniform_01_sample;
    double accumulated = 0.0;
    size_t chosen_flat_idx = probabilities_.size() - 1;
    for (size_t i = 0; i < probabilities_.size(); ++i) {
        accumulated += probabilities_.flat(i);
        if (accumulated >= target) {
            chosen_flat_idx = i;
            break;
        }
    }

    const vector<size_t> data_idxs = row_major_linear_to_coords(
        chosen_flat_idx, probabilities_
    );
    
    vector<Hand> out;
    for (size_t p = 0; p < meta_->alive_players_idx_.nAlive(); ++p) {
        Hand h = meta_->data_idx_to_hand_[p][data_idxs[p]];
        out.push_back(h);
    }
    return out;
}

const vector<Hand>& JointHandRange::getPlayerHands(int player_idx) const {
    return meta_->data_idx_to_hand_[meta_->alive_players_idx_.aIdx(player_idx)];
}

vector<double> JointHandRange::getPlayerHandProbabilities(int player_idx) const {
    // sum over all axes except the player index
    size_t alive_player_index = meta_->alive_players_idx_.aIdx(player_idx);
    vector<size_t> axes_to_marginalize;
    for (size_t i = 0; i < meta_->alive_players_idx_.nAlive(); ++i) {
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
    if (player_idx >= meta_->alive_players_idx_.nPlayers()) {
        throw invalid_argument("JointHandRange::updateGivenAction: player_idx out of range");
    }

    int ap_i = meta_->alive_players_idx_.aIdx(player_idx);
    if (meta_->n_hands_in_range_[ap_i] != p_of_action_given_hand.size()) {
        throw invalid_argument("JointHandRange::updateGivenAction: size mismatch");
    }

    // P(h | action) ∝ P(h) * P(action | h_p): scale every hyperplane that fixes player p's hand
    // broadcast likelihood (reshape 1D → (1,…,dims[p],…,1)) so we can multiply in a single operation.
    
    // convert vector to 1D xarray
    xt::xarray<double> likelihood_1d = xt::adapt(
        p_of_action_given_hand, {meta_->n_hands_in_range_[ap_i]}
    );

    vector<size_t> broadcast_idx(meta_->alive_players_idx_.nAlive(), 1);
    broadcast_idx[ap_i] = meta_->n_hands_in_range_[ap_i];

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

    for (size_t pl = 0; pl < meta_->alive_players_idx_.nAlive(); ++pl) {
        const vector<Hand>& data_idx_to_hand = meta_->data_idx_to_hand_[pl];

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
    for (const vector<size_t>& data_idxs : meta_->alive_data_idxs_) {
        double situation_prob = probabilities_[data_idxs];

        array<bool, 52> situation_alive_mask = alive_cards_mask;
        for (size_t pl = 0; pl < meta_->alive_players_idx_.nAlive(); ++pl) {
            const size_t pl_data_idx = data_idxs[pl];
            const vector<Hand>& data_idx_to_hand = meta_->data_idx_to_hand_[pl];
            const Hand h = data_idx_to_hand[pl_data_idx];
            situation_alive_mask[h[0]] = false;
            situation_alive_mask[h[1]] = false;
        }

        double remaining = 52.0 - meta_->alive_players_idx_.nAlive() * 2.0 - double(dead_cards_.size());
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
    // marginalized tensor axis `axis` is the axis-th selected player
    vector<size_t> selected_players_alive_idxs;
    for (int player_idx : player_idxs) {
        selected_players_alive_idxs.push_back(meta_->alive_players_idx_.aIdx(player_idx));
    }
    auto selected_players_first_view = xt::transpose(probabilities_, selected_players_alive_idxs);
    // marginalize over the players not in player_idxs
    // create a lower-dimensional xarray with the dimensions of the players in player_idxs

    vector<size_t> axes_to_marginalize;
    for (size_t i = selected_players_alive_idxs.size(); i < meta_->alive_players_idx_.nAlive(); ++i) {
        axes_to_marginalize.push_back(i);
    }

    auto marginalized_probabilities = \
        xt::eval(xt::sum(selected_players_first_view, axes_to_marginalize));

    // iterate over flat data, convert flat index to hands, record hands and the probability
    // todo maybe there is a more efficient way to do this, skip sure zero probability hands
    for (size_t flat_i = 0; flat_i < marginalized_probabilities.size(); ++flat_i) {
        double probability = marginalized_probabilities.flat(flat_i);
        // some hands may have probability 0 due to dead cards, filter them here
        if (probability == 0.0) { continue; }

        vector<Hand> hands;
        // flat_i indexes a joint cell; axis_coords[axis] is the hand slot on the axis-th selected-player dimension
        const vector<size_t> axis_coords =
            row_major_linear_to_coords(flat_i, marginalized_probabilities);
        for (size_t axis = 0; axis < selected_players_alive_idxs.size(); ++axis) {
            // selected alive player (pl_alive_idx is the full-tensor alive index, not always equal to axis)
            const size_t pl_alive_idx = selected_players_alive_idxs[axis];
            // hand slot corresponding to the axis = the index of the hand on the axis
            const size_t hand_slot = axis_coords[axis];
            const vector<Hand>& data_idx_to_hand = meta_->data_idx_to_hand_[pl_alive_idx];
            Hand h = data_idx_to_hand[hand_slot];
            hands.push_back(h);
        }
        hand_range_data.joint_hands.push_back(std::move(hands));
        hand_range_data.probabilities.push_back(probability);
    }

    return hand_range_data;
}


JointHandRange::HandRangeData JointHandRange::getHandRangeData() const {
    // TODO if loop over the whole flat data is efficent enough / consider alternatives
    
    // use all players, no need to marginalize
    HandRangeData hand_range_data;
    hand_range_data.player_idxs = meta_->alive_players_idx_.alivePlayers();

    // Full tensor axes are 0..nAlive-1, so alive index equals to index over the data axis
    vector<size_t> selected_players_alive_idxs;
    for (int player_seat : hand_range_data.player_idxs) {
        selected_players_alive_idxs.push_back(meta_->alive_players_idx_.aIdx(player_seat));
    }
    
    // iterate over flat data, convert flat index to hands, record hands and the probability
    // todo maybe there is a more efficient way to do this, skip sure zero probability hands
    for (size_t flat_i = 0; flat_i < probabilities_.size(); ++flat_i) {
        double probability = probabilities_.flat(flat_i);
        // some hands may have probability 0, filter them here
        if (probability == 0.0) { continue; }

        vector<Hand> hands;
        // flat_i indexes a joint cell; axis_coords[axis] is the hand slot on tensor axis `axis`
        const vector<size_t> axis_coords = row_major_linear_to_coords(flat_i, probabilities_);
        for (size_t axis = 0; axis < selected_players_alive_idxs.size(); ++axis) {
            // alive player corresponds to the axis
            const size_t pl_alive_idx = selected_players_alive_idxs[axis];
            // hand slot corresponding to the axis = the index of the hand on the axis
            const size_t hand_slot = axis_coords[axis];
            const vector<Hand>& data_idx_to_hand = meta_->data_idx_to_hand_[pl_alive_idx];
            Hand h = data_idx_to_hand[hand_slot];
            hands.push_back(h);
        }
        hand_range_data.joint_hands.push_back(std::move(hands));
        hand_range_data.probabilities.push_back(probability);
    }

    return hand_range_data;
}