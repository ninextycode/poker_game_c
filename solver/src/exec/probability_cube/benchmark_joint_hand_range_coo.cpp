// Benchmark JointHandRange (dense xtensor cube) vs JointHandRangeCOO (sparse support).
//
// Usage: probability_cube_benchmark_joint_hand_range_coo_solver_exec
//          --players {2,3} [--range-fraction F] [--dead-cards N] [-n ITERS] [--verify]

#include "solver/exec/probability_cube/joint_hand_range_coo.h"

#include "hand_data/hand.h"
#include "solver/round_cards/hand_range.h"
#include "solver/round_cards/joint_hand_range.h"

#include <CLI/CLI.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <limits>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

using namespace std;

// =============================================================================
// JointHandRangeCOO implementation (exec-local; header in solver/include)
// =============================================================================

size_t JointHandRangeCOO::coordsToFlat(
    const vector<size_t>& coords,
    const vector<size_t>& shape
) {
    size_t flat = 0;
    size_t stride = 1;
    for (int p = static_cast<int>(shape.size()) - 1; p >= 0; --p) {
        flat += coords[static_cast<size_t>(p)] * stride;
        stride *= shape[p];
    }
    return flat;
}

void JointHandRangeCOO::rebuildFlatIndex() {
    flat_to_support_pos_.clear();
    flat_to_support_pos_.reserve(support_probs_.size());
    const vector<size_t>& shape = cube_indexing_->nHandsInRange();
    for (size_t i = 0; i < support_coords_.size(); ++i) {
        const size_t flat = coordsToFlat(support_coords_[i], shape);
        flat_to_support_pos_[flat] = i;
    }
}

void JointHandRangeCOO::renormalize() {
    double sum = 0.0;
    for (double p : support_probs_) {
        sum += p;
    }
    if (sum <= 0.0) {
        throw logic_error("JointHandRangeCOO: joint distribution weights do not sum to positive");
    }
    const double inv = 1.0 / sum;
    for (double& p : support_probs_) {
        p *= inv;
    }
}

JointHandRangeCOO::JointHandRangeCOO(
    const vector<optional<HandRange>>& ranges,
    vector<uint8_t> dead_cards
) :
    cube_indexing_(make_shared<CubeIndexing>(ranges, dead_cards)),
    dead_cards_(std::move(dead_cards))
{
    const LivePlayersIdx& alive_players_idx = cube_indexing_->alivePlayersIdx();
    const vector<vector<size_t>>& alive_data_idxs = cube_indexing_->aliveDataIdxs();

    support_coords_.reserve(alive_data_idxs.size());
    support_probs_.reserve(alive_data_idxs.size());

    for (const vector<size_t>& data_idxs : alive_data_idxs) {
        double weight_product = 1.0;
        for (size_t ap_i = 0; ap_i < alive_players_idx.nAlive(); ++ap_i) {
            const int player_idx = alive_players_idx.sIdx(ap_i);
            const Hand& h = cube_indexing_->dataIdxToHand(ap_i, data_idxs[ap_i]);
            weight_product *= ranges[player_idx]->getWeightByIndex(Hand::to1326Index(h));
        }
        support_coords_.push_back(data_idxs);
        support_probs_.push_back(weight_product);
    }

    renormalize();
    rebuildFlatIndex();
}

double JointHandRangeCOO::getProbability(const vector<Hand>& hands) const {
    if (hands.size() != cube_indexing_->alivePlayersIdx().nAlive()) {
        throw invalid_argument("JointHandRangeCOO::getProbability: wrong number of hands");
    }

    const vector<size_t> data_idxs = cube_indexing_->handsToDataIndex(hands);
    if (data_idxs.empty()) {
        return 0.0;
    }

    const size_t flat = coordsToFlat(data_idxs, cube_indexing_->nHandsInRange());
    const auto it = flat_to_support_pos_.find(flat);
    if (it == flat_to_support_pos_.end()) {
        return 0.0;
    }
    return support_probs_[it->second];
}

vector<Hand> JointHandRangeCOO::sampleHelper(double uniform_01_sample) const {
    if (!(uniform_01_sample >= 0.0 && uniform_01_sample <= 1.0)) {
        throw invalid_argument("JointHandRangeCOO::sampleHelper: sample not in [0,1]");
    }

    const double target = uniform_01_sample;
    double accumulated = 0.0;
    size_t chosen = support_probs_.size() - 1;
    for (size_t i = 0; i < support_probs_.size(); ++i) {
        accumulated += support_probs_[i];
        if (accumulated >= target) {
            chosen = i;
            break;
        }
    }
    return cube_indexing_->cubeCoordsToJointHands(support_coords_[chosen]);
}

const vector<Hand>& JointHandRangeCOO::getPlayerHands(int player_idx) const {
    return cube_indexing_->getPlayerHands(player_idx);
}

vector<double> JointHandRangeCOO::getPlayerHandProbabilities(int player_idx) const {
    const size_t ap_i = static_cast<size_t>(cube_indexing_->alivePlayersIdx().aIdx(player_idx));
    const size_t n_hands = cube_indexing_->nHandsInRange(ap_i);
    vector<double> out(n_hands, 0.0);

    for (size_t i = 0; i < support_probs_.size(); ++i) {
        out[support_coords_[i][ap_i]] += support_probs_[i];
    }
    return out;
}

void JointHandRangeCOO::updateGivenAction(
    int player_idx,
    const vector<double>& p_of_action_given_hand
) {
    if (player_idx >= cube_indexing_->alivePlayersIdx().nPlayers()) {
        throw invalid_argument("JointHandRangeCOO::updateGivenAction: player_idx out of range");
    }

    const size_t ap_i = static_cast<size_t>(cube_indexing_->alivePlayersIdx().aIdx(player_idx));
    if (cube_indexing_->nHandsInRange(ap_i) != p_of_action_given_hand.size()) {
        throw invalid_argument("JointHandRangeCOO::updateGivenAction: size mismatch");
    }

    for (size_t i = 0; i < support_probs_.size(); ++i) {
        support_probs_[i] *= p_of_action_given_hand[support_coords_[i][ap_i]];
    }

    renormalize();
}

void JointHandRangeCOO::updateGivenDeadCard(uint8_t card_idx) {
    if (card_idx >= 52) {
        throw invalid_argument("JointHandRangeCOO::updateGivenDeadCard: card_idx out of range");
    }

    dead_cards_.push_back(card_idx);

    vector<vector<size_t>> new_coords;
    vector<double> new_probs;
    new_coords.reserve(support_coords_.size());
    new_probs.reserve(support_coords_.size());

    for (size_t i = 0; i < support_coords_.size(); ++i) {
        bool uses_card = false;
        for (size_t pl = 0; pl < cube_indexing_->alivePlayersIdx().nAlive(); ++pl) {
            const Hand& hand = cube_indexing_->dataIdxToHand(pl, support_coords_[i][pl]);
            if (hand[0] == card_idx || hand[1] == card_idx) {
                uses_card = true;
                break;
            }
        }
        if (uses_card) {
            continue;
        }
        new_coords.push_back(support_coords_[i]);
        new_probs.push_back(support_probs_[i]);
    }

    support_coords_ = std::move(new_coords);
    support_probs_ = std::move(new_probs);
    renormalize();
    rebuildFlatIndex();
}

array<double, 52> JointHandRangeCOO::getDeckProbabilities() const {
    array<double, 52> deck_probabilities{};
    deck_probabilities.fill(0.0);

    array<bool, 52> alive_cards_mask;
    alive_cards_mask.fill(true);
    for (uint8_t c : dead_cards_) {
        alive_cards_mask[c] = false;
    }

    for (size_t i = 0; i < support_probs_.size(); ++i) {
        const double situation_prob = support_probs_[i];
        const vector<size_t>& data_idxs = support_coords_[i];

        array<bool, 52> situation_alive_mask = alive_cards_mask;
        for (size_t pl = 0; pl < cube_indexing_->alivePlayersIdx().nAlive(); ++pl) {
            const Hand h = cube_indexing_->dataIdxToHand(pl, data_idxs[pl]);
            situation_alive_mask[h[0]] = false;
            situation_alive_mask[h[1]] = false;
        }

        const double remaining = 52.0
            - cube_indexing_->alivePlayersIdx().nAlive() * 2.0
            - static_cast<double>(dead_cards_.size());
        if (remaining <= 0.0) {
            throw logic_error("JointHandRangeCOO::getDeckProbabilities: no remaining cards");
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

JointHandRangeCOO::HandRangeData JointHandRangeCOO::getHandRangeData(
    vector<int> player_idxs
) const {
    HandRangeData hand_range_data;
    hand_range_data.player_idxs = player_idxs;

    vector<size_t> selected_alive_idxs;
    selected_alive_idxs.reserve(player_idxs.size());
    for (int player_idx : player_idxs) {
        selected_alive_idxs.push_back(
            static_cast<size_t>(cube_indexing_->alivePlayersIdx().aIdx(player_idx))
        );
    }

    vector<size_t> subset_shape;
    subset_shape.reserve(selected_alive_idxs.size());
    for (size_t alive_idx : selected_alive_idxs) {
        subset_shape.push_back(cube_indexing_->nHandsInRange(alive_idx));
    }

    // Project each support entry onto the kept axes, sort by row-major flat key,
    // then linearly merge runs with the same key (marginalize by summation).
    vector<pair<size_t, double>> projected_probs;
    projected_probs.reserve(support_probs_.size());

    for (size_t i = 0; i < support_probs_.size(); ++i) {
        const double prob = support_probs_[i];
        if (prob == 0.0) {
            continue;
        }

        vector<size_t> projected;
        projected.reserve(selected_alive_idxs.size());
        for (size_t alive_idx : selected_alive_idxs) {
            projected.push_back(support_coords_[i][alive_idx]);
        }
        projected_probs.emplace_back(coordsToFlat(projected, subset_shape), prob);
    }

    sort(projected_probs.begin(), projected_probs.end(),
        [](const pair<size_t, double>& a, const pair<size_t, double>& b) {
            return a.first < b.first;
        });

    for (size_t i = 0; i < projected_probs.size(); ) {
        const size_t flat = projected_probs[i].first;
        double sum = projected_probs[i].second;
        size_t j = i + 1;
        while (j < projected_probs.size() && projected_probs[j].first == flat) {
            sum += projected_probs[j].second;
            ++j;
        }
        if (sum != 0.0) {
            const vector<size_t> axis_coords = cube_indexing_->flatToCoords(flat, player_idxs);
            vector<Hand> hands = cube_indexing_->cubeCoordsToJointHands(axis_coords, player_idxs);
            hand_range_data.joint_hands.push_back(std::move(hands));
            hand_range_data.probabilities.push_back(sum);
        }
        i = j;
    }

    return hand_range_data;
}

JointHandRangeCOO::HandRangeData JointHandRangeCOO::getHandRangeData() const {
    HandRangeData hand_range_data;
    const LivePlayersIdx& alive = cube_indexing_->alivePlayersIdx();
    hand_range_data.player_idxs.reserve(alive.nAlive());
    for (size_t alive_i = 0; alive_i < alive.nAlive(); ++alive_i) {
        hand_range_data.player_idxs.push_back(alive.sIdx(alive_i));
    }

    for (size_t i = 0; i < support_probs_.size(); ++i) {
        const double probability = support_probs_[i];
        if (probability == 0.0) {
            continue;
        }
        vector<Hand> hands = cube_indexing_->cubeCoordsToJointHands(support_coords_[i]);
        hand_range_data.joint_hands.push_back(std::move(hands));
        hand_range_data.probabilities.push_back(probability);
    }

    return hand_range_data;
}

// =============================================================================
// Benchmark
// =============================================================================

namespace {

using Clock = chrono::steady_clock;

constexpr double k_verify_tol = 1e-12;
volatile double g_sink = 0.0;

struct Timings {
    double construct_dense = 0.0;
    double construct_coo = 0.0;
    double get_probability_dense = 0.0;
    double get_probability_coo = 0.0;
    double get_player_probs_dense = 0.0;
    double get_player_probs_coo = 0.0;
    double get_hand_range_data_dense = 0.0;
    double get_hand_range_data_coo = 0.0;
    double get_hand_range_data_subset_dense = 0.0;
    double get_hand_range_data_subset_coo = 0.0;
    double update_action_dense = 0.0;
    double update_action_coo = 0.0;
    double update_dead_card_dense = 0.0;
    double update_dead_card_coo = 0.0;
    double get_deck_probs_dense = 0.0;
    double get_deck_probs_coo = 0.0;
    double sample_dense = 0.0;
    double sample_coo = 0.0;
};

struct Scenario {
    vector<optional<HandRange>> ranges;
    vector<uint8_t> dead_cards;
    int n_players = 0;
    double range_fraction = 1.0;
};

HandRange makeFractionalRange(double fraction, mt19937& rng) {
    HandRange hr = HandRange::createUnifromRange();
    if (fraction >= 1.0) {
        return hr;
    }

    HandRange weighted;
    uniform_real_distribution<double> uni(0.0, 1.0);
    bool any = false;
    for (size_t i = 0; i < 1326; ++i) {
        if (uni(rng) < fraction) {
            const Hand h = Hand::from1326Index(i);
            weighted.setWeight(h[0], h[1], 1.0);
            any = true;
        }
    }
    if (!any) {
        weighted.setWeight(0, 1, 1.0);
    }
    return weighted;
}

Scenario makeScenario(int n_players, double range_fraction, int n_dead_cards, uint64_t seed) {
    if (n_players != 2 && n_players != 3) {
        throw invalid_argument("makeScenario: only 2 or 3 players supported");
    }

    mt19937 rng(seed);
    Scenario sc;
    sc.n_players = n_players;
    sc.range_fraction = range_fraction;

    for (int p = 0; p < n_players; ++p) {
        sc.ranges.push_back(makeFractionalRange(range_fraction, rng));
    }

    if (n_dead_cards > 0) {
        array<bool, 52> used{};
        used.fill(false);
        uniform_int_distribution<int> card_dist(0, 51);
        while (static_cast<int>(sc.dead_cards.size()) < n_dead_cards) {
            const uint8_t c = static_cast<uint8_t>(card_dist(rng));
            if (!used[c]) {
                used[c] = true;
                sc.dead_cards.push_back(c);
            }
        }
        sort(sc.dead_cards.begin(), sc.dead_cards.end());
    }

    return sc;
}

vector<Hand> firstHandsPerPlayer(const JointHandRange& jhr, int n_players) {
    vector<Hand> hands;
    hands.reserve(static_cast<size_t>(n_players));
    for (int p = 0; p < n_players; ++p) {
        hands.push_back(jhr.getPlayerHands(p)[0]);
    }
    return hands;
}

vector<Hand> firstHandsPerPlayer(const JointHandRangeCOO& jhr, int n_players) {
    vector<Hand> hands;
    hands.reserve(static_cast<size_t>(n_players));
    for (int p = 0; p < n_players; ++p) {
        hands.push_back(jhr.getPlayerHands(p)[0]);
    }
    return hands;
}

vector<vector<Hand>> collectSupportHands(const JointHandRange& jhr, size_t max_samples) {
    const auto data = jhr.getHandRangeData();
    vector<vector<Hand>> out;
    out.reserve(min(max_samples, data.joint_hands.size()));
    for (size_t i = 0; i < data.joint_hands.size() && i < max_samples; ++i) {
        out.push_back(data.joint_hands[i]);
    }
    return out;
}

vector<int> subsetPlayerIdxs(int n_players) {
    if (n_players == 2) {
        return {0};
    }
    return {0, 1};
}

bool vectorsNear(const vector<double>& a, const vector<double>& b, double tol) {
    if (a.size() != b.size()) {
        return false;
    }
    for (size_t i = 0; i < a.size(); ++i) {
        if (abs(a[i] - b[i]) > tol) {
            return false;
        }
    }
    return true;
}

bool handRangeDataNear(
    const JointHandRange::HandRangeData& a,
    const JointHandRange::HandRangeData& b,
    double tol
) {
    if (a.player_idxs != b.player_idxs) {
        return false;
    }
    if (a.joint_hands.size() != b.joint_hands.size()) {
        return false;
    }

    struct Entry {
        vector<Hand> hands;
        double prob = 0.0;
    };
    vector<Entry> ea;
    vector<Entry> eb;
    ea.reserve(a.joint_hands.size());
    eb.reserve(b.joint_hands.size());

    for (size_t i = 0; i < a.joint_hands.size(); ++i) {
        ea.push_back({a.joint_hands[i], a.probabilities[i]});
        eb.push_back({b.joint_hands[i], b.probabilities[i]});
    }

    auto less_entry = [](const Entry& x, const Entry& y) {
        if (x.hands.size() != y.hands.size()) {
            return x.hands.size() < y.hands.size();
        }
        for (size_t i = 0; i < x.hands.size(); ++i) {
            if (x.hands[i][0] != y.hands[i][0]) {
                return x.hands[i][0] < y.hands[i][0];
            }
            if (x.hands[i][1] != y.hands[i][1]) {
                return x.hands[i][1] < y.hands[i][1];
            }
        }
        return x.prob < y.prob;
    };

    sort(ea.begin(), ea.end(), less_entry);
    sort(eb.begin(), eb.end(), less_entry);

    for (size_t i = 0; i < ea.size(); ++i) {
        if (ea[i].hands.size() != eb[i].hands.size()) {
            return false;
        }
        for (size_t h = 0; h < ea[i].hands.size(); ++h) {
            if (ea[i].hands[h][0] != eb[i].hands[h][0] || ea[i].hands[h][1] != eb[i].hands[h][1]) {
                return false;
            }
        }
        if (abs(ea[i].prob - eb[i].prob) > tol) {
            return false;
        }
    }
    return true;
}

void verifyPair(
    JointHandRange& dense,
    JointHandRangeCOO& coo,
    int n_players,
    const vector<vector<Hand>>& probe_hands
) {
    for (int p = 0; p < n_players; ++p) {
        const vector<double> pd = dense.getPlayerHandProbabilities(p);
        const vector<double> pc = coo.getPlayerHandProbabilities(p);
        if (!vectorsNear(pd, pc, k_verify_tol)) {
            throw runtime_error("verify: getPlayerHandProbabilities mismatch player " + to_string(p));
        }
    }

    for (const vector<Hand>& hands : probe_hands) {
        const double pd = dense.getProbability(hands);
        const double pc = coo.getProbability(hands);
        if (abs(pd - pc) > k_verify_tol) {
            throw runtime_error("verify: getProbability mismatch");
        }
    }

    const auto full_d = dense.getHandRangeData();
    const auto full_c = coo.getHandRangeData();
    if (!handRangeDataNear(full_d, full_c, k_verify_tol)) {
        throw runtime_error("verify: getHandRangeData() mismatch");
    }

    const vector<int> subset = subsetPlayerIdxs(n_players);
    const auto sub_d = dense.getHandRangeData(subset);
    const auto sub_c = coo.getHandRangeData(subset);
    if (!handRangeDataNear(sub_d, sub_c, k_verify_tol)) {
        throw runtime_error("verify: getHandRangeData(subset) mismatch");
    }

    const auto deck_d = dense.getDeckProbabilities();
    const auto deck_c = coo.getDeckProbabilities();
    for (size_t c = 0; c < 52; ++c) {
        if (abs(deck_d[c] - deck_c[c]) > k_verify_tol) {
            throw runtime_error("verify: getDeckProbabilities mismatch");
        }
    }

    for (double u : {0.0, 0.25, 0.5, 0.75, 0.999999}) {
        const vector<Hand> sd = dense.sampleHelper(u);
        const vector<Hand> sc = coo.sampleHelper(u);
        if (sd.size() != sc.size()) {
            throw runtime_error("verify: sampleHelper size mismatch");
        }
        for (size_t i = 0; i < sd.size(); ++i) {
            if (sd[i][0] != sc[i][0] || sd[i][1] != sc[i][1]) {
                throw runtime_error("verify: sampleHelper mismatch at u=" + to_string(u));
            }
        }
    }
}

vector<vector<double>> makeLikelihoods(const JointHandRange& jhr, int n_players, mt19937& rng) {
    vector<vector<double>> out;
    uniform_real_distribution<double> uni(0.05, 1.0);
    for (int p = 0; p < n_players; ++p) {
        const size_t n = jhr.getPlayerHands(p).size();
        vector<double> like(n);
        for (size_t i = 0; i < n; ++i) {
            like[i] = uni(rng);
        }
        out.push_back(std::move(like));
    }
    return out;
}

uint8_t pickDeadCardForUpdate(const JointHandRange& jhr, mt19937& rng) {
    const auto hands0 = jhr.getPlayerHands(0);
    if (hands0.empty()) {
        throw runtime_error("pickDeadCardForUpdate: empty player hands");
    }
    uniform_int_distribution<size_t> hand_dist(0, hands0.size() - 1);
    const Hand& h = hands0[hand_dist(rng)];
    uniform_int_distribution<int> card_pick(0, 1);
    return h[static_cast<size_t>(card_pick(rng))];
}

template<typename Fn>
double timeIt(int iters, Fn&& fn) {
    const auto t0 = Clock::now();
    for (int i = 0; i < iters; ++i) {
        fn(i);
    }
    const auto t1 = Clock::now();
    return chrono::duration<double>(t1 - t0).count();
}

Timings runBenchmark(
    const Scenario& sc,
    int iters,
    uint64_t seed
) {
    Timings t;

    JointHandRange dense(sc.ranges, sc.dead_cards);
    JointHandRangeCOO coo(sc.ranges, sc.dead_cards);

    t.construct_dense = 0.0;
    t.construct_coo = 0.0;
    {
        const auto t0 = Clock::now();
        for (int i = 0; i < iters; ++i) {
            JointHandRange tmp(sc.ranges, sc.dead_cards);
            g_sink += tmp.getProbability(firstHandsPerPlayer(tmp, sc.n_players));
        }
        t.construct_dense = chrono::duration<double>(Clock::now() - t0).count();
    }
    {
        const auto t0 = Clock::now();
        for (int i = 0; i < iters; ++i) {
            JointHandRangeCOO tmp(sc.ranges, sc.dead_cards);
            g_sink += tmp.getProbability(firstHandsPerPlayer(tmp, sc.n_players));
        }
        t.construct_coo = chrono::duration<double>(Clock::now() - t0).count();
    }

    const vector<vector<Hand>> probes = collectSupportHands(dense, 64);
    const vector<int> subset = subsetPlayerIdxs(sc.n_players);

    mt19937 rng(seed);
    const vector<vector<double>> likelihoods = makeLikelihoods(dense, sc.n_players, rng);
    const uint8_t dead_card = pickDeadCardForUpdate(dense, rng);

    // Pre-clone objects for update benchmarks so timed loops measure only the
    // update (in-place mutation), not CubeIndexing / support reconstruction.
    vector<JointHandRange> dense_action_pool(static_cast<size_t>(iters), dense);
    vector<JointHandRangeCOO> coo_action_pool(static_cast<size_t>(iters), coo);
    vector<JointHandRange> dense_dead_pool(static_cast<size_t>(iters), dense);
    vector<JointHandRangeCOO> coo_dead_pool(static_cast<size_t>(iters), coo);

    t.get_probability_dense = timeIt(iters, [&](int) {
        for (const vector<Hand>& h : probes) {
            g_sink += dense.getProbability(h);
        }
    });
    t.get_probability_coo = timeIt(iters, [&](int) {
        for (const vector<Hand>& h : probes) {
            g_sink += coo.getProbability(h);
        }
    });

    t.get_player_probs_dense = timeIt(iters, [&](int) {
        for (int p = 0; p < sc.n_players; ++p) {
            const auto v = dense.getPlayerHandProbabilities(p);
            g_sink += v.empty() ? 0.0 : v[0];
        }
    });
    t.get_player_probs_coo = timeIt(iters, [&](int) {
        for (int p = 0; p < sc.n_players; ++p) {
            const auto v = coo.getPlayerHandProbabilities(p);
            g_sink += v.empty() ? 0.0 : v[0];
        }
    });

    t.get_hand_range_data_dense = timeIt(iters, [&](int) {
        const auto d = dense.getHandRangeData();
        g_sink += d.probabilities.empty() ? 0.0 : d.probabilities[0];
    });
    t.get_hand_range_data_coo = timeIt(iters, [&](int) {
        const auto d = coo.getHandRangeData();
        g_sink += d.probabilities.empty() ? 0.0 : d.probabilities[0];
    });

    t.get_hand_range_data_subset_dense = timeIt(iters, [&](int) {
        const auto d = dense.getHandRangeData(subset);
        g_sink += d.probabilities.empty() ? 0.0 : d.probabilities[0];
    });
    t.get_hand_range_data_subset_coo = timeIt(iters, [&](int) {
        const auto d = coo.getHandRangeData(subset);
        g_sink += d.probabilities.empty() ? 0.0 : d.probabilities[0];
    });

    t.update_action_dense = timeIt(iters, [&](int i) {
        dense_action_pool[static_cast<size_t>(i)].updateGivenAction(
            i % sc.n_players, likelihoods[static_cast<size_t>(i % sc.n_players)]
        );
        g_sink += dense_action_pool[static_cast<size_t>(i)].getPlayerHandProbabilities(0)[0];
    });
    t.update_action_coo = timeIt(iters, [&](int i) {
        coo_action_pool[static_cast<size_t>(i)].updateGivenAction(
            i % sc.n_players, likelihoods[static_cast<size_t>(i % sc.n_players)]
        );
        g_sink += coo_action_pool[static_cast<size_t>(i)].getPlayerHandProbabilities(0)[0];
    });

    t.update_dead_card_dense = timeIt(iters, [&](int i) {
        dense_dead_pool[static_cast<size_t>(i)].updateGivenDeadCard(dead_card);
        g_sink += dense_dead_pool[static_cast<size_t>(i)].getPlayerHandProbabilities(0)[0];
    });
    t.update_dead_card_coo = timeIt(iters, [&](int i) {
        coo_dead_pool[static_cast<size_t>(i)].updateGivenDeadCard(dead_card);
        g_sink += coo_dead_pool[static_cast<size_t>(i)].getPlayerHandProbabilities(0)[0];
    });

    t.get_deck_probs_dense = timeIt(iters, [&](int) {
        const auto d = dense.getDeckProbabilities();
        g_sink += d[0];
    });
    t.get_deck_probs_coo = timeIt(iters, [&](int) {
        const auto d = coo.getDeckProbabilities();
        g_sink += d[0];
    });

    t.sample_dense = timeIt(iters, [&](int i) {
        const double u = static_cast<double>(i % 1000) / 1000.0;
        const auto h = dense.sampleHelper(u);
        g_sink += static_cast<double>(h[0][0]);
    });
    t.sample_coo = timeIt(iters, [&](int i) {
        const double u = static_cast<double>(i % 1000) / 1000.0;
        const auto h = coo.sampleHelper(u);
        g_sink += static_cast<double>(h[0][0]);
    });

    return t;
}

void printTimingRow(const string& name, double dense_s, double coo_s, int iters) {
    const double dense_us = dense_s * 1e6 / static_cast<double>(iters);
    const double coo_us = coo_s * 1e6 / static_cast<double>(iters);
    const double ratio = coo_us > 0.0 ? dense_us / coo_us : 0.0;
    cout << left << setw(32) << name << right
         << setw(14) << fixed << setprecision(1) << dense_us
         << setw(14) << coo_us
         << setw(10) << setprecision(3) << ratio << "  (dense/coo)\n";
}

void printReport(
    const Scenario& sc,
    size_t support_size,
    size_t cube_size,
    int iters,
    const Timings& t
) {
    const double collision_pct = cube_size > 0
        ? 100.0 * (1.0 - static_cast<double>(support_size) / static_cast<double>(cube_size))
        : 0.0;

    cout << "\n=== JointHandRange dense vs COO ===\n";
    cout << "players=" << sc.n_players
         << " range_fraction=" << sc.range_fraction
         << " dead_cards=" << sc.dead_cards.size()
         << " iters=" << iters << '\n';
    cout << "support=" << support_size
         << " cube=" << cube_size
         << " collision=" << fixed << setprecision(2) << collision_pct << "%\n\n";

    cout << left << setw(32) << "operation" << right
         << setw(14) << "dense(us)" << setw(14) << "coo(us)" << setw(10) << "ratio" << '\n';
    cout << string(70, '-') << '\n';

    printTimingRow("construct", t.construct_dense, t.construct_coo, iters);
    printTimingRow("getProbability", t.get_probability_dense, t.get_probability_coo, iters);
    printTimingRow("getPlayerHandProbabilities", t.get_player_probs_dense, t.get_player_probs_coo, iters);
    printTimingRow("getHandRangeData()", t.get_hand_range_data_dense, t.get_hand_range_data_coo, iters);
    printTimingRow("getHandRangeData(subset)", t.get_hand_range_data_subset_dense, t.get_hand_range_data_subset_coo, iters);
    printTimingRow("updateGivenAction", t.update_action_dense, t.update_action_coo, iters);
    printTimingRow("updateGivenDeadCard", t.update_dead_card_dense, t.update_dead_card_coo, iters);
    printTimingRow("getDeckProbabilities", t.get_deck_probs_dense, t.get_deck_probs_coo, iters);
    printTimingRow("sampleHelper", t.sample_dense, t.sample_coo, iters);

    cout << "\nsink=" << g_sink << '\n';
}

}  // namespace

int main(int argc, char** argv) {
    int n_players = 2;
    double range_fraction = 0.2;
    int n_dead_cards = 3;
    int iters = 200;
    uint64_t seed = 42;
    bool run_verify = true;
    bool run_both = false;

    CLI::App app{"Benchmark JointHandRange (dense) vs JointHandRangeCOO"};
    app.add_option("--players", n_players, "Number of players (2 or 3)")
        ->check(CLI::IsMember({2, 3}));
    app.add_option("--range-fraction", range_fraction, "Fraction of hands kept per player (1.0 = uniform)")
        ->check(CLI::Range(0.01, 1.0));
    app.add_option("--dead-cards", n_dead_cards, "Number of dead community cards at construction")
        ->default_val(3);
    app.add_option("-n,--iters", iters, "Timing iterations per operation")->default_val(200);
    app.add_option("--seed", seed, "RNG seed")->default_val(42ULL);
    app.add_flag("--verify", run_verify, "Verify COO matches dense before timing")->default_val(true);
    app.add_flag("--both", run_both, "Run benchmarks for both 2 and 3 players");
    CLI11_PARSE(app, argc, argv);

    if (iters <= 0) {
        cerr << "iters must be > 0\n";
        return 2;
    }

    const vector<int> player_counts = run_both ? vector<int>{2, 3} : vector<int>{n_players};

    try {
        for (int np : player_counts) {
            const Scenario sc = makeScenario(np, range_fraction, n_dead_cards, seed + static_cast<uint64_t>(np));

            JointHandRange dense(sc.ranges, sc.dead_cards);
            JointHandRangeCOO coo(sc.ranges, sc.dead_cards);

            const size_t support_size = coo.supportSize();
            const size_t cube_size = make_shared<CubeIndexing>(sc.ranges, sc.dead_cards)->cubeSize();

            if (run_verify) {
                const vector<vector<Hand>> probes = collectSupportHands(dense, 128);
                verifyPair(dense, coo, np, probes);

                JointHandRange dense_u = dense;
                JointHandRangeCOO coo_u = coo;
                mt19937 rng(seed + 999);
                const auto likes = makeLikelihoods(dense_u, np, rng);
                dense_u.updateGivenAction(0, likes[0]);
                coo_u.updateGivenAction(0, likes[0]);
                verifyPair(dense_u, coo_u, np, probes);

                JointHandRange dense_d = dense;
                JointHandRangeCOO coo_d = coo;
                const uint8_t dc = pickDeadCardForUpdate(dense_d, rng);
                dense_d.updateGivenDeadCard(dc);
                coo_d.updateGivenDeadCard(dc);
                verifyPair(dense_d, coo_d, np, probes);

                cout << "[verify] players=" << np << " OK\n";
            }

            const Timings timings = runBenchmark(sc, iters, seed + 1234);
            printReport(sc, support_size, cube_size, iters, timings);
        }
    } catch (const exception& e) {
        cerr << "error: " << e.what() << '\n';
        return 1;
    }

    return 0;
}
