#include <gtest/gtest.h>

#include "hand_data/card.h"
#include "hand_data/hand.h"
#include "solver/exec/postflop_deal_ranges.h"
#include "solver/round_cards/card_sampler.h"
#include "solver/round_cards/hand_range.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

using namespace std;

namespace {

/** Same indexing as `HandRange::handToIndex` / `getHandByIndex`. */
size_t handTo1326Index(const Hand& h) {
    const uint8_t high = max(h[0], h[1]);
    const uint8_t low = min(h[0], h[1]);
    return static_cast<size_t>(high) * (high - 1) / 2 + low;
}

bool handTouchesFlop(const Hand& hand, const array<uint8_t, 3>& flop) {
    return hand[0] == flop[0] || hand[0] == flop[1] || hand[0] == flop[2]
        || hand[1] == flop[0] || hand[1] == flop[1] || hand[1] == flop[2];
}

bool handsOverlap(const Hand& a, const Hand& b) {
    return a[0] == b[0] || a[0] == b[1] || a[1] == b[0] || a[1] == b[1];
}

/**
 * Preflop 13×13 matrix (169 cells): diagonal = pairs; for ranks r_hi > r_lo, suited at (r_hi, r_lo),
 * offsuit at (r_lo, r_hi). Flat index row-major: row * 13 + col.
 */
int canonical13x13FromHand(const Hand& h) {
    const uint8_t r0 = static_cast<uint8_t>(h[0] / 4);
    const uint8_t r1 = static_cast<uint8_t>(h[1] / 4);
    if (r0 == r1) {
        return static_cast<int>(r0) * 13 + static_cast<int>(r0);
    }
    const uint8_t s0 = static_cast<uint8_t>(h[0] % 4);
    const uint8_t s1 = static_cast<uint8_t>(h[1] % 4);
    const uint8_t rh = max(r0, r1);
    const uint8_t rl = min(r0, r1);
    if (s0 == s1) {
        return static_cast<int>(rh) * 13 + static_cast<int>(rl);
    }
    return static_cast<int>(rl) * 13 + static_cast<int>(rh);
}

string canonical13x13Label(int idx) {
    const int row = idx / 13;
    const int col = idx % 13;
    if (row == col) {
        return string(1, Card::rankToChar(static_cast<uint8_t>(row))) + string(1, Card::rankToChar(static_cast<uint8_t>(row)));
    }
    const char hi = Card::rankToChar(static_cast<uint8_t>(max(row, col)));
    const char lo = Card::rankToChar(static_cast<uint8_t>(min(row, col)));
    if (row > col) {
        return string{hi, lo, 's'};
    }
    return string{hi, lo, 'o'};
}

/**
 * Under product-reject with frozen flop, joint P(h0,h1) ∝ w0(h0)*w1(h1) on feasible pairs.
 * Returns normalized marginals for seat 0 and partition function Z.
 */
void computeSeat0MarginalProductReject(
    const array<uint8_t, 3>& flop,
    const HandRange& range_mp,
    const HandRange& range_btn,
    array<double, 1326>& marginal0,
    double& z_out
) {
    marginal0.fill(0.0);
    double z = 0.0;

    for (size_t i = 0; i < 1326; ++i) {
        const Hand h0 = HandRange::getHandByIndex(i);
        if (handTouchesFlop(h0, flop)) {
            continue;
        }
        const double w0 = range_mp.getWeightByIndex(i);
        if (w0 <= 0.0) {
            continue;
        }
        double sum_w1 = 0.0;
        for (size_t j = 0; j < 1326; ++j) {
            const Hand h1 = HandRange::getHandByIndex(j);
            if (handTouchesFlop(h1, flop)) {
                continue;
            }
            if (handsOverlap(h0, h1)) {
                continue;
            }
            const double w1 = range_btn.getWeightByIndex(j);
            if (w1 > 0.0) {
                sum_w1 += w1;
            }
        }
        const double mass = w0 * sum_w1;
        marginal0[i] = mass;
        z += mass;
    }

    if (z <= 0.0) {
        throw runtime_error("computeSeat0MarginalProductReject: zero partition");
    }
    for (double& p : marginal0) {
        p /= z;
    }
    z_out = z;
}

void computeSeat1MarginalProductReject(
    const array<uint8_t, 3>& flop,
    const HandRange& range_mp,
    const HandRange& range_btn,
    array<double, 1326>& marginal1,
    double& z_out
) {
    marginal1.fill(0.0);
    double z = 0.0;

    for (size_t j = 0; j < 1326; ++j) {
        const Hand h1 = HandRange::getHandByIndex(j);
        if (handTouchesFlop(h1, flop)) {
            continue;
        }
        const double w1 = range_btn.getWeightByIndex(j);
        if (w1 <= 0.0) {
            continue;
        }
        double sum_w0 = 0.0;
        for (size_t i = 0; i < 1326; ++i) {
            const Hand h0 = HandRange::getHandByIndex(i);
            if (handTouchesFlop(h0, flop)) {
                continue;
            }
            if (handsOverlap(h0, h1)) {
                continue;
            }
            const double w0 = range_mp.getWeightByIndex(i);
            if (w0 > 0.0) {
                sum_w0 += w0;
            }
        }
        const double mass = w1 * sum_w0;
        marginal1[j] = mass;
        z += mass;
    }

    if (z <= 0.0) {
        throw runtime_error("computeSeat1MarginalProductReject: zero partition");
    }
    for (double& p : marginal1) {
        p /= z;
    }
    z_out = z;
}

void marginal1326ToBuckets13x13(
    const array<double, 1326>& marginal,
    array<double, 169>& buckets
) {
    buckets.fill(0.0);
    for (size_t i = 0; i < 1326; ++i) {
        const Hand h = HandRange::getHandByIndex(i);
        const int b = canonical13x13FromHand(h);
        buckets[static_cast<size_t>(b)] += marginal[i];
    }
}

struct PostflopSamplerFixture {
    HandRange range_mp;
    HandRange range_btn;
    array<uint8_t, 3> flop{};
    array<double, 1326> marginal0{};
    array<double, 1326> marginal1{};
    array<double, 169> bucket_mass_mp{};
    array<double, 169> bucket_mass_btn{};

    explicit PostflopSamplerFixture(array<uint8_t, 3> flop_in)
        : flop(flop_in) {
        range_mp.setWeightsByCanonicalPreflop(makeUtgOpenRangeWeights());
        range_btn.setWeightsByCanonicalPreflop(makeBBCallCappedRangeWeights());
        double z0 = 0.0;
        double z1 = 0.0;
        computeSeat0MarginalProductReject(flop, range_mp, range_btn, marginal0, z0);
        computeSeat1MarginalProductReject(flop, range_mp, range_btn, marginal1, z1);
        marginal1326ToBuckets13x13(marginal0, bucket_mass_mp);
        marginal1326ToBuckets13x13(marginal1, bucket_mass_btn);
    }

    CardSampler makeSampler(uint64_t seed) const {
        vector<optional<HandRange>> deal_ranges;
        deal_ranges.emplace_back(range_mp);
        deal_ranges.emplace_back(range_btn);
        CardSampler sampler(std::move(deal_ranges), seed);
        sampler.freezeFlop(flop);
        return sampler;
    }
};

/** Pearson chi-square: categories with E < min_expected merged into one tail bin. */
double chiSquareGoodnessFitMergedTail(
    const vector<size_t>& counts,
    const vector<double>& prob,
    int n_samples,
    double min_expected
) {
    vector<size_t> big;
    double p_tail = 0.0;
    size_t obs_tail = 0;
    for (size_t k = 0; k < counts.size(); ++k) {
        if (prob[k] <= 0.0) {
            continue;
        }
        const double e = prob[k] * static_cast<double>(n_samples);
        if (e >= min_expected) {
            big.push_back(k);
        } else {
            p_tail += prob[k];
            obs_tail += counts[k];
        }
    }

    double chi2 = 0.0;
    for (size_t k : big) {
        const double e = prob[k] * static_cast<double>(n_samples);
        const double o = static_cast<double>(counts[k]);
        const double diff = o - e;
        chi2 += (diff * diff) / e;
    }
    if (p_tail > 1e-15) {
        const double e = p_tail * static_cast<double>(n_samples);
        const double o = static_cast<double>(obs_tail);
        const double diff = o - e;
        chi2 += (diff * diff) / e;
    }
    return chi2;
}

int countDfMergedTail(const vector<double>& prob, int n_samples, double min_expected) {
    int bins = 0;
    double p_tail = 0.0;
    for (double p : prob) {
        if (p <= 0.0) {
            continue;
        }
        if (p * static_cast<double>(n_samples) >= min_expected) {
            ++bins;
        } else {
            p_tail += p;
        }
    }
    if (p_tail > 1e-15) {
        ++bins;
    }
    return max(1, bins - 1);
}

} // namespace

TEST(CardSamplerPostflop, StructuralInvariants) {
    // As 6h 7h — same style as CLI postflop solver examples
    const PostflopSamplerFixture fx({Card::cardStringToIndex("As"),
        Card::cardStringToIndex("6h"),
        Card::cardStringToIndex("7h")});
    constexpr int k_samples = 5000;
    uint64_t seed = 0xC0FFEEULL;

    for (int t = 0; t < k_samples; ++t) {
        CardSampler sampler = fx.makeSampler(seed ^ static_cast<uint64_t>(t) * 0xD6E8FEB47CFEULL);
        vector<Hand> hands;
        array<uint8_t, 5> community{};
        ASSERT_NO_THROW(sampler.sampleRoundCards(hands, community));
        ASSERT_EQ(hands.size(), 2u);

        EXPECT_EQ(community[0], fx.flop[0]);
        EXPECT_EQ(community[1], fx.flop[1]);
        EXPECT_EQ(community[2], fx.flop[2]);

        array<bool, 52> used{};
        for (uint8_t c : fx.flop) {
            EXPECT_FALSE(used[c]);
            used[c] = true;
        }
        for (const Hand& h : hands) {
            EXPECT_FALSE(used[h[0]]);
            EXPECT_FALSE(used[h[1]]);
            used[h[0]] = true;
            used[h[1]] = true;
        }
        for (int k = 3; k < 5; ++k) {
            EXPECT_FALSE(used[community[static_cast<size_t>(k)]]);
            used[community[static_cast<size_t>(k)]] = true;
        }
    }
}

TEST(CardSamplerPostflop, SeatZeroMarginalChiSquare) {
    const PostflopSamplerFixture fx({Card::cardStringToIndex("Ah"),
        Card::cardStringToIndex("Kd"),
        Card::cardStringToIndex("7c")});

    constexpr int n_samples = 400000;
    vector<size_t> counts(1326, 0);
    uint64_t base = 1;

    for (int i = 0; i < n_samples; ++i) {
        CardSampler sampler = fx.makeSampler(base ^ static_cast<uint64_t>(i) * 0x9e3779b97f4a7c15ULL);
        vector<Hand> hands;
        array<uint8_t, 5> community{};
        sampler.sampleRoundCards(hands, community);
        ++counts[handTo1326Index(hands[0])];
    }

    vector<double> prob(1326);
    for (size_t k = 0; k < 1326; ++k) {
        prob[k] = fx.marginal0[k];
    }

    const double chi2 = chiSquareGoodnessFitMergedTail(counts, prob, n_samples, 5.0);
    const int df = countDfMergedTail(prob, n_samples, 5.0);
    const double loose_cap = static_cast<double>(df) + 12.0 * sqrt(2.0 * static_cast<double>(df));
    EXPECT_LT(chi2, loose_cap) << "chi2=" << chi2 << " df~=" << df;
}

TEST(CardSamplerPostflop, Canonical13x13BucketsWithPositiveMassAreSeen) {
    /**
     * Same weighted ranges as `hollow_mccfr_track_postflop.cpp`: MP open (`makeMpOpenRangeWeights`)
     * vs BTN flat capped (`makeBtnCallCappedRangeWeights`), joint deal with frozen flop.
     */
    HandRange range_mp;
    range_mp.setWeightsByCanonicalPreflop(makeUtgOpenRangeWeights());
    HandRange range_btn;
    range_btn.setWeightsByCanonicalPreflop(makeBBCallCappedRangeWeights());

    const array<uint8_t, 3> flop{Card::cardStringToIndex("Ah"),
        Card::cardStringToIndex("Kd"),
        Card::cardStringToIndex("7c")};

    array<double, 1326> marginal0{};
    array<double, 1326> marginal1{};
    double z = 0.0;
    computeSeat0MarginalProductReject(flop, range_mp, range_btn, marginal0, z);
    computeSeat1MarginalProductReject(flop, range_mp, range_btn, marginal1, z);

    array<double, 169> bucket_mass_mp{};
    array<double, 169> bucket_mass_btn{};
    marginal1326ToBuckets13x13(marginal0, bucket_mass_mp);
    marginal1326ToBuckets13x13(marginal1, bucket_mass_btn);

    auto make_postflop_sampler = [&](uint64_t seed) {
        vector<optional<HandRange>> deal_ranges;
        deal_ranges.emplace_back(range_mp);
        deal_ranges.emplace_back(range_btn);
        CardSampler sampler(std::move(deal_ranges), seed);
        sampler.freezeFlop(flop);
        return sampler;
    };

    constexpr int k_samples = 500000;
    /** Require at least one hit when expected count ≥ 1 (avoids flaky demands on tiny masses). */
    constexpr double k_min_expected_hits = 1.0;

    array<size_t, 169> seen_mp{};
    array<size_t, 169> seen_btn{};
    uint64_t base = 0xBADC0FFEULL;

    for (int i = 0; i < k_samples; ++i) {
        CardSampler sampler = make_postflop_sampler(base ^ static_cast<uint64_t>(i) * 0x9e3779b97f4a7c15ULL);
        vector<Hand> hands;
        array<uint8_t, 5> community{};
        sampler.sampleRoundCards(hands, community);
        ASSERT_EQ(hands.size(), 2u);
        ++seen_mp[static_cast<size_t>(canonical13x13FromHand(hands[0]))];
        ++seen_btn[static_cast<size_t>(canonical13x13FromHand(hands[1]))];
    }

    for (int b = 0; b < 169; ++b) {
        const double p_mp = bucket_mass_mp[static_cast<size_t>(b)];
        const double p_btn = bucket_mass_btn[static_cast<size_t>(b)];
        const double e_mp = p_mp * static_cast<double>(k_samples);
        const double e_btn = p_btn * static_cast<double>(k_samples);

        if (e_mp >= k_min_expected_hits) {
            EXPECT_GE(seen_mp[static_cast<size_t>(b)], 1u)
                << "MP (seat0) missed 13x13 canonical " << canonical13x13Label(b) << " (idx " << b
                << ") with expected count " << e_mp;
        }
        if (e_btn >= k_min_expected_hits) {
            EXPECT_GE(seen_btn[static_cast<size_t>(b)], 1u)
                << "BTN (seat1) missed 13x13 canonical " << canonical13x13Label(b) << " (idx " << b
                << ") with expected count " << e_btn;
        }
    }
}
