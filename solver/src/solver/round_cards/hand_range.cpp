#include "solver/round_cards/hand_range.h"

#include "solver/binary_utils/binary_utils.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
using namespace std;

namespace {

/// Magic for `HandRange` binary files: ASCII `HR1326` + version byte 1 + NUL padding to 8 bytes.
constexpr array<char, 8> k_hand_range_file_magic = {
    'H', 'R', '1', '3', '2', '6', '\x01', '\0'
};

constexpr array<char, 8> k_hand_range_file_magic_uniform = {
    'H', 'R', 'U', 'N', 'I', 'F', '\x01', '\0'
};

constexpr size_t k_hand_range_payload_bytes = 1326 * sizeof(double);
constexpr size_t k_hand_range_file_bytes = 8 + k_hand_range_payload_bytes;

void write_f64_le(ostream& out, double v) {
    uint64_t u = 0;
    static_assert(sizeof(double) == sizeof(uint64_t));
    memcpy(&u, &v, sizeof(v));
    BinaryUtils::writeU64(out, u);
}

double read_f64_le(istream& in) {
    const uint64_t u = BinaryUtils::readU64(in);
    double v{};
    memcpy(&v, &u, sizeof(v));
    return v;
}

} // namespace

HandRange::HandRange(bool is_uniform) :
    probability_weights_(is_uniform ? nullopt : make_optional<array<double, 1326>>())
{
}

HandRange HandRange::createUnifromRange() {
    return HandRange(true);
}

HandRange HandRange::createRangeFromWeights(const unordered_map<string, double>& weights) {
    HandRange hr(false);
    hr.setWeightsByMap(weights);
    return hr;
}

HandRange HandRange::createRangeFromJson(const json& weights) {
    if (weights.contains("uniform") && weights["uniform"].get<bool>()) {
        return createUnifromRange();
    }

    HandRange hr(false);
    hr.setWeightsByJson(weights);
    return hr;
}


bool HandRange::isUniform() const {
    return !probability_weights_.has_value(); 
}


HandRange::IterateJointHands::IterateJointHands(
    const vector<HandRange>& ranges,
    const vector<uint8_t>& dead_cards
) : 
    ranges_(ranges),
    dead_mask_()
{
    dead_mask_.fill(false);
    for (uint8_t c : dead_cards) { dead_mask_[c] = true; }

    const size_t n = ranges_.size();
    if (n == 0) {
        throw logic_error("HandRange::IterateJointHands: no ranges");
    }

    indices_.assign(n, 0);
    bool found = false;
    // try to find an initial index
    for (size_t j = 0; j < 1326; ++j) {
        indices_[0] = j;
        if (fillIndicesAfterAdvance(1)) {
            found = true;
            break;
        }
    }

    if (!found) {
        throw logic_error("HandRange::IterateJointHands: could not find an inital index");
    }
}

vector<Hand> HandRange::IterateJointHands::getHands() const {
    if (!hasValue()) {
        throw logic_error("HandRange::IterateJointHands::getHands: no value");
    }
    return *hands_;
}

double HandRange::IterateJointHands::getWeightProduct() const {
    if (!hasValue()) {
        throw logic_error("HandRange::IterateJointHands::getWeightProduct: no value");
    }
    return *weight_product_;
}

bool HandRange::IterateJointHands::hasValue() const {
    return hands_.has_value() && weight_product_.has_value();
}


bool HandRange::IterateJointHands::advance() {
    if (!hasValue()) { return false; }

    // choose the smallest possible index to advance
    const size_t n = ranges_.size();
    for (int p = static_cast<int>(n) - 1; p >= 0; --p) {
        uint64_t used = 0;
        // we try to advance index p, all previous indices are used to label the cards in use
        for (size_t i = 0; i < static_cast<size_t>(p); ++i) {
            const Hand& h = HandRange::getHandByIndex(indices_[i]);
            used |= (uint64_t{1} << h[0]) | (uint64_t{1} << h[1]);
        }

        for (size_t j = indices_[static_cast<size_t>(p)] + 1; j < 1326; ++j) {
            const double w = ranges_[static_cast<size_t>(p)].getWeightByIndex(j);
            if (w <= 0.0) { continue; }
            const Hand& h = HandRange::getHandByIndex(j);
            
            if (dead_mask_[h[0]] || dead_mask_[h[1]]) { continue; }

            const uint64_t b0 = uint64_t{1} << h[0];
            const uint64_t b1 = uint64_t{1} << h[1];
            if ((used & b0) != uint64_t{} || (used & b1) != uint64_t{}) {
                continue;
            }

            // successful advance for index at position p
            indices_[static_cast<size_t>(p)] = j;

            // try to fill the indices after the advanced index
            // if successful, return true
            // if not successful, continue to the next index
            if (fillIndicesAfterAdvance(static_cast<size_t>(p) + 1)) {
                return true;
            }
        }
    }

    // if the loop ends without finding a valid index, return false
    hands_.reset();
    weight_product_.reset();
    return false;
}


bool HandRange::IterateJointHands::fillIndicesAfterAdvance(size_t advance_idx) {
    // we just advanced the index at position advance_idx
    const size_t n = ranges_.size();
    uint64_t used = 0;
    // label all the hands at indices before it as used
    for (size_t i = 0; i < advance_idx; ++i) {
        const Hand& h = HandRange::getHandByIndex(indices_[i]);
        used |= (uint64_t{1} << h[0]) | (uint64_t{1} << h[1]);
    }

    // pick the smallest possible index for positions after advance_idx
    for (size_t i = advance_idx; i < n; ++i) {
        bool placed = false;
        for (size_t j = 0; j < 1326; ++j) {
            const double w = ranges_[i].getWeightByIndex(j);
            if (w <= 0.0) { continue; }
            const Hand& h = HandRange::getHandByIndex(j);
            if (dead_mask_[h[0]] || dead_mask_[h[1]]) { continue; }

            const uint64_t b0 = uint64_t{1} << h[0];
            const uint64_t b1 = uint64_t{1} << h[1];
            if ((used & b0) != uint64_t{} || (used & b1) != uint64_t{}) {
                continue;
            }

            // successful placement for index at position i
            indices_[i] = j;
            placed = true;
            used |= b0 | b1;
            break;
        }

        if (!placed) { return false; }
    }

    return rebuildData();
}

bool HandRange::IterateJointHands::rebuildData() {
    // build the hands and weight product pointed at by the iterator
    double prod = 1.0;
    vector<Hand> hs;
    hs.reserve(indices_.size());
    for (size_t i = 0; i < indices_.size(); ++i) {
        const size_t ix = indices_[i];
        prod *= ranges_[i].getWeightByIndex(ix);
        hs.push_back(HandRange::getHandByIndex(ix));
    }
    hands_ = std::move(hs);
    weight_product_ = prod;
    return true;
}

// -----------------------------------------------------------------------------
// HandRange
// -----------------------------------------------------------------------------

bool HandRange::handUsesDeadCard(const Hand& hand, array<bool, 52>& dead_mask) {
    return dead_mask[hand[0]] || dead_mask[hand[1]];
}

bool HandRange::areHandsDisjoint(const vector<Hand>& hands) {
    if (hands.empty()) { return true; }
    array<bool, 52> used;
    used.fill(false);
    used[hands[0][0]] = true;
    used[hands[0][1]] = true;

    for (size_t i = 1; i < hands.size(); ++i) {
        if (handUsesDeadCard(hands[i], used)) { return false; }
        used[hands[i][0]] = true;
        used[hands[i][1]] = true;
    }

    return true;
}

void HandRange::serialize(const filesystem::path& path) const {
    ofstream out(path, ios::binary);
    if (!out) {
        throw runtime_error("HandRange::serialize: cannot open " + path.string());
    }

    if (isUniform()) {
        BinaryUtils::writeMagic8(out, k_hand_range_file_magic_uniform);
        return;
    }

    BinaryUtils::writeMagic8(out, k_hand_range_file_magic);
    for (size_t i = 0; i < 1326; ++i) {
        write_f64_le(out, probability_weights_->at(i));
    }
    if (!out) {
        throw runtime_error("HandRange::serialize: write failed " + path.string());
    }
}

HandRange HandRange::deserialize(const filesystem::path& path) {
    const auto sz = filesystem::file_size(path);
    if (sz != k_hand_range_file_bytes) {
        throw runtime_error(
            "HandRange::deserialize: wrong file size for " + path.string() + " (expected "
            + to_string(k_hand_range_file_bytes) + ", got " + to_string(sz) + ")"
        );
    }
    ifstream in(path, ios::binary);
    if (!in) {
        throw runtime_error("HandRange::deserialize: cannot open " + path.string());
    }

    bool is_uniform = BinaryUtils::readCheckMagic8(in, k_hand_range_file_magic_uniform);
    if (is_uniform) {
        return createUnifromRange();
    } else {
        // seek back to the beginning of the file
        in.seekg(0, ios::beg);
    }

    BinaryUtils::readExpectMagic8(in, k_hand_range_file_magic, "HandRange::deserialize: bad magic");
    HandRange hr(false);
    for (size_t i = 0; i < 1326; ++i) {
        hr.probability_weights_->at(i) = read_f64_le(in);
    }
    BinaryUtils::ensureNoTrailingData(in, "HandRange::deserialize: trailing bytes after payload");
    return hr;
}

array<size_t, 6> HandRange::pairHandToIndices(uint8_t rank) const {
    if (rank > 12) {
        throw invalid_argument("HandSampler::pairHandToIndices: rank must be in [0, 12]");
    }
    array<size_t, 6> out{};
    size_t k = 0;
    for (uint8_t s1 = 0; s1 < 4; ++s1) {
        for (uint8_t s2 = s1 + 1; s2 < 4; ++s2) {
            const uint8_t c1 = static_cast<uint8_t>(rank * 4 + s1);
            const uint8_t c2 = static_cast<uint8_t>(rank * 4 + s2);
            out[k++] = handToIndex(c1, c2);
        }
    }
    return out;
}

array<size_t, 4> HandRange::suitedHandToIndices(uint8_t rank1, uint8_t rank2) const {
    const uint8_t r_high = max(rank1, rank2);
    const uint8_t r_low = min(rank1, rank2);
    if (r_high > 12 || r_low > 12) {
        throw invalid_argument("HandSampler::suitedHandToIndices: rank must be in [0, 12]");
    }
    if (r_high == r_low) {
        throw invalid_argument("HandSampler::suitedHandToIndices: suited is undefined for a pocket pair");
    }
    array<size_t, 4> out{};
    for (uint8_t s = 0; s < 4; ++s) {
        const uint8_t c_high = static_cast<uint8_t>(r_high * 4 + s);
        const uint8_t c_low = static_cast<uint8_t>(r_low * 4 + s);
        out[s] = handToIndex(c_high, c_low);
    }
    return out;
}

array<size_t, 12> HandRange::offsuitHandToIndices(uint8_t rank1, uint8_t rank2) const {
    const uint8_t r_high = max(rank1, rank2);
    const uint8_t r_low = min(rank1, rank2);
    if (r_high > 12 || r_low > 12) {
        throw invalid_argument("HandSampler::offsuitHandToIndices: rank must be in [0, 12]");
    }
    if (r_high == r_low) {
        throw invalid_argument("HandSampler::offsuitHandToIndices: use pairHandToIndices for pairs");
    }
    array<size_t, 12> out{};
    size_t k = 0;
    for (uint8_t s1 = 0; s1 < 4; ++s1) {
        for (uint8_t s2 = 0; s2 < 4; ++s2) {
            if (s1 == s2) { continue; }
            const uint8_t c_high = static_cast<uint8_t>(r_high * 4 + s1);
            const uint8_t c_low = static_cast<uint8_t>(r_low * 4 + s2);
            out[k++] = handToIndex(c_high, c_low);
        }
    }
    return out;
}

void HandRange::setWeightsByMap(const unordered_map<string, double>& weights) {
    probability_weights_->fill(0.0);
    for (const auto& [hand_str, weight] : weights) {
        if (hand_str.size() < 4) {
            uint8_t rank1 = Card::charToRank(hand_str[0]);
            uint8_t rank2 = Card::charToRank(hand_str[1]);
            bool suited =  hand_str.size() > 2 && hand_str[2] == 's';
            setWeight(rank1, rank2, suited, weight);
        } else if (hand_str.size() == 4) {
            Card card1(hand_str.substr(0, 2));
            Card card2(hand_str.substr(2, 2));
            setWeight(card1, card2, weight);
        } else {
            throw invalid_argument("HandRange::setWeightsByMap: invalid hand string: " + hand_str);
        }
    }
}

void HandRange::setWeightsByJson(const json& weights) {
    probability_weights_->fill(0.0);
    for (const auto& [hand_str, weight] : weights.items()) {
        const double w = weight.get<double>();
        if (hand_str.size() < 4) {
            uint8_t rank1 = Card::charToRank(hand_str[0]);
            uint8_t rank2 = Card::charToRank(hand_str[1]);
            bool suited = hand_str.size() > 2 && hand_str[2] == 's';
            setWeight(rank1, rank2, suited, w);
        } else if (hand_str.size() == 4) {
            Card card1(hand_str.substr(0, 2));
            Card card2(hand_str.substr(2, 2));
            setWeight(card1, card2, w);
        } else {
            throw invalid_argument("HandRange::setWeightsByJson: invalid hand string: " + hand_str);
        }
    }
}

namespace {

template <size_t N>
bool all_weights_equal(const array<double, 1326>& pw, const array<size_t, N>& idxs) {
    const double w0 = pw[idxs[0]];
    for (size_t i = 1; i < N; ++i) {
        if (pw[idxs[i]] != w0) {
            return false;
        }
    }
    return true;
}

string abbrev_pair_key(uint8_t rank) {
    const char c = Card::rankToChar(rank);
    return string(2, c);
}

string abbrev_suited_key(uint8_t r_high, uint8_t r_low) {
    return string{
        Card::rankToChar(r_high),
        Card::rankToChar(r_low),
        's',
    };
}

string abbrev_offsuit_key(uint8_t r_high, uint8_t r_low) {
    return string{
        Card::rankToChar(r_high),
        Card::rankToChar(r_low),
        'o',
    };
}

} // namespace

json HandRange::getWeightsAsJson() const {
    json weights = json::object();
    if (isUniform()) {
        weights["uniform"] = true;
        return weights;
    }

    for (int r_high = 12; r_high >= 0; --r_high) {
        for (int r_low = r_high; r_low >= 0; --r_low) {
            if (r_high == r_low) {
                const auto idxs = pairHandToIndices(r_high);
                if (all_weights_equal(*probability_weights_, idxs)) {
                    weights[abbrev_pair_key(r_high)] = probability_weights_->at(idxs[0]);
                } else {
                    for (const size_t idx : idxs) {
                        const Hand h = getHandByIndex(idx);
                        weights[h.toShortString()] = probability_weights_->at(idx);
                    }
                }
            } else {
                // we iterate over "13 choose 2" hands, so a suited and unsuited version falls into the same loop step
                const uint8_t hi = static_cast<uint8_t>(r_high);
                const uint8_t lo = static_cast<uint8_t>(r_low);
                
                const auto s_idxs = suitedHandToIndices(hi, lo);
                if (all_weights_equal(*probability_weights_, s_idxs)) {
                    weights[abbrev_suited_key(hi, lo)] = probability_weights_->at(s_idxs[0]);
                } else {
                    for (const size_t idx : s_idxs) {
                        const Hand h = getHandByIndex(idx);
                        weights[h.toShortString()] = probability_weights_->at(idx);
                    }
                }

                const auto o_idxs = offsuitHandToIndices(hi, lo);
                if (all_weights_equal(*probability_weights_, o_idxs)) {
                    weights[abbrev_offsuit_key(hi, lo)] = probability_weights_->at(o_idxs[0]);
                } else {
                    for (const size_t idx : o_idxs) {
                        const Hand h = getHandByIndex(idx);
                        weights[h.toShortString()] = probability_weights_->at(idx);
                    }
                }
            }
        }
    }
    return weights;
}

void HandRange::setWeight(uint8_t card1, uint8_t card2, double weight) {
    if (isUniform()) { 
        throw runtime_error("HandRange::setWeight: cannot set weight for uniform range");
    }
    probability_weights_->at(handToIndex(card1, card2)) = weight;
}

void HandRange::setWeight(uint8_t rank1, uint8_t rank2, bool suited, double weight) {
    const uint8_t r_high = max(rank1, rank2);
    const uint8_t r_low = min(rank1, rank2);
    if (r_high == r_low) {
        for (size_t idx : pairHandToIndices(r_high)) {
            probability_weights_->at(idx) = weight;
        }
    } else if (suited) {
        for (size_t idx : suitedHandToIndices(rank1, rank2)) {
            probability_weights_->at(idx) = weight;
        }
    } else {
        for (size_t idx : offsuitHandToIndices(rank1, rank2)) {
            probability_weights_->at(idx) = weight;
        }
    }
}

double HandRange::getWeight(uint8_t card1, uint8_t card2) const {
    if (isUniform()) { return 1.0; }
    return probability_weights_->at(handToIndex(card1, card2));
}

double HandRange::getWeight(uint8_t rank1, uint8_t rank2, bool suited) const {
    if (isUniform()) { return 1.0; }

    const uint8_t r_high = max(rank1, rank2);
    const uint8_t r_low = min(rank1, rank2);
    if (r_high == r_low) {
        const auto idxs = pairHandToIndices(r_high);
        return getMeanWeight(idxs);
    }
    if (suited) {
        const auto idxs = suitedHandToIndices(rank1, rank2);
        return getMeanWeight(idxs);
    }
    const auto idxs = offsuitHandToIndices(rank1, rank2);
    return getMeanWeight(idxs);
}

Hand HandRange::getHandByIndex(size_t index) {
    return HandRange::index_to_hand_[index];
}

double HandRange::getWeightByIndex(size_t index) const {
    if (isUniform()) { return 1.0; }
    return probability_weights_->at(index);
}

array<Hand, 1326> HandRange::getHandsByIndices() {
    return index_to_hand_;
}

array<double, 1326> HandRange::getProbabilities(const vector<uint8_t>& dead_cards) const {
    if (isUniform()) {
        array<double, 1326> probabilities;
        probabilities.fill(1.0 / 1326.0);
        return probabilities;
    }

    array<double, 1326> probabilities;
    array<bool, 52> dead_cards_mask = {false};
    for (uint8_t card : dead_cards) {
        dead_cards_mask[card] = true;
    }

    double total_weight = 0.0;
    for (size_t index = 0; index < 1326; ++index) {
        if (dead_cards_mask[index_to_hand_[index][0]] || dead_cards_mask[index_to_hand_[index][1]]) {
            continue;
        }
        total_weight += getWeightByIndex(index);
    }

    for (size_t index = 0; index < 1326; ++index) {
        const Hand candidate = HandRange::getHandByIndex(index);
        if (dead_cards_mask[candidate[0]] || dead_cards_mask[candidate[1]]) {
            continue;
        }
        probabilities[index] = getWeightByIndex(index) / total_weight;
    }

    return probabilities;
}

array<bool, 1326> HandRange::getAliveHandsMask(const vector<uint8_t>& dead_cards) const {
    array<bool, 1326> alive_hands_mask;
    alive_hands_mask.fill(false);

    array<bool, 52> dead_cards_mask;
    dead_cards_mask.fill(false);
    for (uint8_t card : dead_cards) {
        dead_cards_mask[card] = true;
    }

    for (size_t index = 0; index < 1326; ++index) {
        const Hand candidate = HandRange::getHandByIndex(index);
        if (
            getWeightByIndex(index) <= 0.0
            || dead_cards_mask[candidate[0]]
            || dead_cards_mask[candidate[1]]
        ) {
            continue;
        }
        alive_hands_mask[index] = true;
    }
    return alive_hands_mask;
}

HandRange::JointProbabilityMap HandRange::getJointProbability(
    const vector<HandRange>& ranges,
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
        throw logic_error("HandRange::getJointProbability: zero weight");
    }

    for (auto& entry : raw) {
        entry.second /= sum;
    }
    return raw;
}

uint64_t HandRange::countJointSupport(const vector<HandRange>& ranges, const vector<uint8_t>& dead_cards) {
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