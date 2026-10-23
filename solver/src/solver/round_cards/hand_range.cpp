#include "solver/round_cards/hand_range.h"

#include "solver/serialization/binary_utils.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
using namespace std;

// ============================================================================
// HandRange::CHandRangeIt
// ============================================================================

HandRange::CHandRangeIt::CHandRangeIt(
    const array<double, 1326>* weights_ptr, size_t index
) : weights_ptr(weights_ptr), index(index) {}

Hand HandRange::CHandRangeIt::operator*() const {
    return indexToHand(index);
}

bool HandRange::CHandRangeIt::operator==(const CHandRangeIt& other) const {
    return index == other.index && weights_ptr == other.weights_ptr;
}

HandRange::CHandRangeIt& HandRange::CHandRangeIt::operator++() {
    ++index;
    if (weights_ptr != nullptr) {
        while (index < 1326 && (*weights_ptr)[index] <= 0.0) {
            ++index;
        }
    }
    return *this;
}


// ============================================================================
// HandRange
// ============================================================================

HandRange::const_iterator HandRange::begin() const {
    const array<double, 1326>* weights_ptr =
        isUniform() ? nullptr : &probability_weights_.value();
    size_t index = 0;
    if (weights_ptr != nullptr) {
        while (index < 1326 && (*weights_ptr)[index] <= 0.0) {
            ++index;
        }
    }
    return CHandRangeIt(weights_ptr, index);
}

HandRange::const_iterator HandRange::end() const {
    const array<double, 1326>* weights_ptr =
        isUniform() ? nullptr : &probability_weights_.value();
    return CHandRangeIt(weights_ptr, 1326);
}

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
constexpr size_t k_hand_range_uniform_file_bytes = 8;

void write_f64_le(ostream& out, double v) {
    uint64_t u = 0;
    static_assert(sizeof(double) == sizeof(uint64_t));
    memcpy(&u, &v, sizeof(v));
    BinaryUtils::write<uint64_t>(out, u);
}

double read_f64_le(istream& in) {
    const uint64_t u = BinaryUtils::read<uint64_t>(in);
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
    // a uniform range is stored as its 8-byte magic only, a weighted one as magic + payload
    const auto sz = filesystem::file_size(path);
    if (sz != k_hand_range_file_bytes && sz != k_hand_range_uniform_file_bytes) {
        throw runtime_error(
            "HandRange::deserialize: wrong file size for " + path.string() + " (expected "
            + to_string(k_hand_range_file_bytes) + " or "
            + to_string(k_hand_range_uniform_file_bytes) + ", got " + to_string(sz) + ")"
        );
    }
    ifstream in(path, ios::binary);
    if (!in) {
        throw runtime_error("HandRange::deserialize: cannot open " + path.string());
    }

    bool is_uniform = BinaryUtils::readCheckMagic8(in, k_hand_range_file_magic_uniform);
    if (is_uniform) {
        BinaryUtils::ensureNoTrailingData(in, "HandRange::deserialize: trailing bytes after uniform magic");
        return createUnifromRange();
    } else {
        // seek back to the beginning of the file
        in.seekg(0, ios::beg);
    }

    // not a uniform hand range - expect full size
    if (sz != k_hand_range_file_bytes) {
        throw runtime_error(
            "HandRange::deserialize: wrong file size for weighted range " + path.string()
            + " (expected " + to_string(k_hand_range_file_bytes) + ", got " + to_string(sz) + ")"
        );
    }
    BinaryUtils::readExpectMagic8(in, k_hand_range_file_magic, "HandRange::deserialize: bad magic");
    HandRange hr(false);
    for (size_t i = 0; i < 1326; ++i) {
        const double w = read_f64_le(in);
        hr.setWeightByIndex(i, w);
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
                        const Hand h = Hand::from1326Index(idx);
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
                        const Hand h = Hand::from1326Index(idx);
                        weights[h.toShortString()] = probability_weights_->at(idx);
                    }
                }

                const auto o_idxs = offsuitHandToIndices(hi, lo);
                if (all_weights_equal(*probability_weights_, o_idxs)) {
                    weights[abbrev_offsuit_key(hi, lo)] = probability_weights_->at(o_idxs[0]);
                } else {
                    for (const size_t idx : o_idxs) {
                        const Hand h = Hand::from1326Index(idx);
                        weights[h.toShortString()] = probability_weights_->at(idx);
                    }
                }
            }
        }
    }
    return weights;
}

void HandRange::setWeightByIndex(size_t index, double weight) {
    if (isUniform()) {
        throw runtime_error("HandRange::setWeightByIndex: cannot set weight for uniform range");
    }
    if (weight < 0.0) {
        throw invalid_argument("HandRange::setWeightByIndex: weight must be non-negative");
    }
    probability_weights_->at(index) = weight;
}

void HandRange::setWeight(uint8_t card1, uint8_t card2, double weight) {
    setWeightByIndex(handToIndex(card1, card2), weight);
}

void HandRange::setWeight(uint8_t rank1, uint8_t rank2, bool suited, double weight) {
    const uint8_t r_high = max(rank1, rank2);
    const uint8_t r_low = min(rank1, rank2);
    if (r_high == r_low) {
        for (size_t idx : pairHandToIndices(r_high)) {
            setWeightByIndex(idx, weight);
        }
    } else if (suited) {
        for (size_t idx : suitedHandToIndices(rank1, rank2)) {
            setWeightByIndex(idx, weight);
        }
    } else {
        for (size_t idx : offsuitHandToIndices(rank1, rank2)) {
            setWeightByIndex(idx, weight);
        }
    }
}

double HandRange::getWeight(const Hand& hand) const {
    if (isUniform()) { return 1.0; }
    return probability_weights_->at(handToIndex(hand));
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

double HandRange::getWeightByIndex(size_t index) const {
    if (isUniform()) { return 1.0; }
    return probability_weights_->at(index);
}

array<Hand, 1326> HandRange::getHandsByIndices() {
    return hand_table::k_from1326_index_table;
}

array<double, 1326> HandRange::getProbabilities(const vector<uint8_t>& dead_cards) const {
    array<double, 1326> probabilities;
    probabilities.fill(0.0);

    array<bool, 52> dead_cards_mask;
    dead_cards_mask.fill(false);
    for (uint8_t card : dead_cards) {
        dead_cards_mask[card] = true;
    }

    double total_weight = 0.0;
    for (size_t index = 0; index < 1326; ++index) {
        const Hand& h = hand_table::k_from1326_index_table[index];
        if (dead_cards_mask[h[0]] || dead_cards_mask[h[1]]) {
            continue;
        }
        total_weight += getWeightByIndex(index);
    }

    if (total_weight == 0.0) {
        return probabilities;
    }

    for (size_t index = 0; index < 1326; ++index) {
        const Hand& h = hand_table::k_from1326_index_table[index];
        if (dead_cards_mask[h[0]] || dead_cards_mask[h[1]]) {
            continue;
        }
        probabilities[index] = getWeightByIndex(index) / total_weight;
    }

    return probabilities;
}

array<bool, 1326> HandRange::getAliveHandsMask(span<const uint8_t> dead_cards) const {
    array<bool, 1326> alive_hands_mask;
    alive_hands_mask.fill(false);

    array<bool, 52> dead_cards_mask;
    dead_cards_mask.fill(false);
    for (uint8_t card : dead_cards) {
        dead_cards_mask[card] = true;
    }

    for (size_t index = 0; index < 1326; ++index) {
        const Hand candidate = Hand::from1326Index(index);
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

vector<Hand> HandRange::getAliveHands(span<const uint8_t> dead_cards) const {
    array<bool, 1326> alive_hands_mask = getAliveHandsMask(dead_cards);
    vector<Hand> hands;
    for (size_t i = 0; i < alive_hands_mask.size(); ++i) {
        if (alive_hands_mask[i]) {
            hands.push_back(Hand::from1326Index(i));
        }
    }
    return hands;
}