/**
 * Smoke / throughput test for `CardSampler` with the same postflop deal setup as
 * `hollow_mccfr_track_postflop`: MP open + BTN call-capped ranges, frozen flop
 * (fixed As 6h 7c), product-reject joint sampling.
 *
 * Also verifies that every 1326 combo in those ranges that can appear on this
 * board (and has a disjoint opponent combo with positive weight) is hit at least
 * once over the run; every dealt hand has positive 1326 weight; and at 13×13
 * bucket level every feasible nonzero-mass bucket is seen while zero-mass
 * buckets are never sampled.
 *
 * Usage:
 *   sampling_test_solver_exec [-n N] [--seed S]
 */

#include "solver/exec/postflop_deal_ranges.h"
#include "solver/round_cards/card_sampler.h"
#include "solver/round_cards/hand_range.h"
#include "hand_data/card.h"

#include <CLI/CLI.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <string>
#include <unordered_map>
#include <vector>

using namespace std;

namespace {

/** Same indexing as `HandRange::handToIndex` / `getHandByIndex`. */
size_t handTo1326Index(const Hand& h) {
    const uint8_t high = max(h[0], h[1]);
    const uint8_t low = min(h[0], h[1]);
    return static_cast<size_t>(low) * static_cast<size_t>(103u - low) / 2u
        + (static_cast<size_t>(high) - static_cast<size_t>(low) - 1u);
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

int canonical13x13FromPreflopKey(const string& c) {
    if (c.size() < 2) {
        return -1;
    }
    const uint8_t r0 = Card::charToRank(c[0]);
    const uint8_t r1 = Card::charToRank(c[1]);
    if (r0 == r1) {
        return static_cast<int>(r0) * 13 + static_cast<int>(r0);
    }
    const bool suited = c.size() > 2 && c[2] == 's';
    const uint8_t rh = max(r0, r1);
    const uint8_t rl = min(r0, r1);
    if (suited) {
        return static_cast<int>(rh) * 13 + static_cast<int>(rl);
    }
    return static_cast<int>(rl) * 13 + static_cast<int>(rh);
}

array<bool, 169> nonzeroBucketsFromPreflopMap(const unordered_map<string, double>& m) {
    array<bool, 169> out{};
    out.fill(false);
    for (const auto& [key, w] : m) {
        if (w > 0.0) {
            const int b = canonical13x13FromPreflopKey(key);
            if (b >= 0 && b < 169) {
                out[static_cast<size_t>(b)] = true;
            }
        }
    }
    return out;
}

bool flopBoardMatches(
    const vector<uint8_t>& community,
    const array<uint8_t, 3>& flop_sorted
) {
    if (community.size() < 3) {
        return false;
    }
    array<uint8_t, 3> got{community[0], community[1], community[2]};
    array<uint8_t, 3> want{flop_sorted[0], flop_sorted[1], flop_sorted[2]};
    sort(got.begin(), got.end());
    sort(want.begin(), want.end());
    return got == want;
}

bool hasDisjointOpponentCombo(
    const Hand& hero,
    const HandRange& opp,
    const array<uint8_t, 3>& flop
) {
    for (size_t j = 0; j < 1326; ++j) {
        const Hand h1 = HandRange::getHandByIndex(j);
        if (handTouchesFlop(h1, flop)) {
            continue;
        }
        if (handsOverlap(hero, h1)) {
            continue;
        }
        if (opp.getWeightByIndex(j) <= 0.0) {
            continue;
        }
        return true;
    }
    return false;
}

} // namespace

int main(int argc, char** argv) {
    int n_samples = 1'000'000;
    uint64_t base_seed = 1;

    CLI::App app{"CardSampler postflop deal test (MP vs BTN, flop As 6h 7c)"};
    app.add_option("-n,--samples", n_samples, "Number of samples")->check(CLI::PositiveNumber);
    app.add_option("--seed", base_seed, "RNG seed base (XOR’d with iteration index like postflop exec)");
    CLI11_PARSE(app, argc, argv);

    const uint8_t f0 = Card::cardStringToIndex("As");
    const uint8_t f1 = Card::cardStringToIndex("6h");
    const uint8_t f2 = Card::cardStringToIndex("7c");
    if (f0 == f1 || f0 == f2 || f1 == f2) {
        cerr << "Internal error: fixed flop cards must be distinct\n";
        return 1;
    }
    const array<uint8_t, 3> flop_arr{f0, f1, f2};

    const auto map_mp = makeUtgOpenRangeWeights();
    const auto map_btn = makeBBCallCappedRangeWeights();
    const array<bool, 169> bucket_nonzero_mp = nonzeroBucketsFromPreflopMap(map_mp);
    const array<bool, 169> bucket_nonzero_btn = nonzeroBucketsFromPreflopMap(map_btn);

    HandRange range_mp = HandRange::createRangeFromWeights(map_mp);
    HandRange range_btn = HandRange::createRangeFromWeights(map_btn);

    array<bool, 1326> must_see_mp{};
    array<bool, 1326> must_see_btn{};
    size_t need_mp = 0;
    size_t need_btn = 0;

    for (size_t i = 0; i < 1326; ++i) {
        const Hand h = HandRange::getHandByIndex(i);

        if (!handTouchesFlop(h, flop_arr) && range_mp.getWeightByIndex(i) > 0.0
            && hasDisjointOpponentCombo(h, range_btn, flop_arr)) {
            must_see_mp[i] = true;
            ++need_mp;
        }
        if (!handTouchesFlop(h, flop_arr) && range_btn.getWeightByIndex(i) > 0.0
            && hasDisjointOpponentCombo(h, range_mp, flop_arr)) {
            must_see_btn[i] = true;
            ++need_btn;
        }
    }

    array<bool, 169> must_see_bucket_mp{};
    array<bool, 169> must_see_bucket_btn{};
    size_t need_bucket_mp = 0;
    size_t need_bucket_btn = 0;
    for (size_t i = 0; i < 1326; ++i) {
        if (must_see_mp[i]) {
            const size_t b = static_cast<size_t>(canonical13x13FromHand(HandRange::getHandByIndex(i)));
            if (!must_see_bucket_mp[b]) {
                must_see_bucket_mp[b] = true;
                ++need_bucket_mp;
            }
        }
        if (must_see_btn[i]) {
            const size_t b = static_cast<size_t>(canonical13x13FromHand(HandRange::getHandByIndex(i)));
            if (!must_see_bucket_btn[b]) {
                must_see_bucket_btn[b] = true;
                ++need_bucket_btn;
            }
        }
    }

    vector<optional<HandRange>> deal_ranges;
    deal_ranges.emplace_back(range_mp);
    deal_ranges.emplace_back(range_btn);

    CardSampler deal_sampler(std::move(deal_ranges), base_seed);
    deal_sampler.freezeFlop(flop_arr);

    vector<Hand> hands;
    vector<uint8_t> community;

    array<bool, 1326> seen_mp{};
    array<bool, 1326> seen_btn{};
    array<bool, 169> seen_bucket_mp{};
    array<bool, 169> seen_bucket_btn{};
    uint64_t mismatch_flop = 0;
    uint64_t overlap_hands = 0;
    uint64_t out_of_support_mp = 0;
    uint64_t out_of_support_btn = 0;
    uint64_t sample_in_zero_bucket_mp = 0;
    uint64_t sample_in_zero_bucket_btn = 0;

    const auto t0 = chrono::steady_clock::now();

    for (int i = 1; i <= n_samples; ++i) {
        deal_sampler.seed(base_seed ^ (static_cast<uint64_t>(i) * UINT64_C(0x9e3779b97f4a7c15)));
        hands.clear();
        deal_sampler.sampleCards(hands, community);

        if (!flopBoardMatches(community, flop_arr)) {
            ++mismatch_flop;
        }
        if (hands.size() >= 2) {
            const Hand& a = hands[0];
            const Hand& b = hands[1];
            if (a[0] == b[0] || a[0] == b[1] || a[1] == b[0] || a[1] == b[1]) {
                ++overlap_hands;
            }
            const size_t ia = handTo1326Index(a);
            const size_t ib = handTo1326Index(b);
            const size_t ba = static_cast<size_t>(canonical13x13FromHand(a));
            const size_t bb = static_cast<size_t>(canonical13x13FromHand(b));

            if (range_mp.getWeightByIndex(ia) <= 0.0) {
                ++out_of_support_mp;
            }
            if (range_btn.getWeightByIndex(ib) <= 0.0) {
                ++out_of_support_btn;
            }
            if (!bucket_nonzero_mp[ba]) {
                ++sample_in_zero_bucket_mp;
            }
            if (!bucket_nonzero_btn[bb]) {
                ++sample_in_zero_bucket_btn;
            }

            seen_bucket_mp[ba] = true;
            seen_bucket_btn[bb] = true;
            if (must_see_mp[ia]) {
                seen_mp[ia] = true;
            }
            if (must_see_btn[ib]) {
                seen_btn[ib] = true;
            }
        }
    }

    const auto t1 = chrono::steady_clock::now();
    const double sec = chrono::duration<double>(t1 - t0).count();

    size_t missed_mp = 0;
    size_t missed_btn = 0;
    for (size_t i = 0; i < 1326; ++i) {
        if (must_see_mp[i] && !seen_mp[i]) {
            ++missed_mp;
        }
        if (must_see_btn[i] && !seen_btn[i]) {
            ++missed_btn;
        }
    }

    size_t missed_bucket_mp = 0;
    size_t missed_bucket_btn = 0;
    for (size_t b = 0; b < 169; ++b) {
        if (must_see_bucket_mp[b] && !seen_bucket_mp[b]) {
            ++missed_bucket_mp;
        }
        if (must_see_bucket_btn[b] && !seen_bucket_btn[b]) {
            ++missed_bucket_btn;
        }
    }
    cout << "flop=As 6h 7c"
         << "  feasible_combos_MP=" << need_mp
         << "  feasible_combos_BTN=" << need_btn
         << "  feasible_13x13_MP=" << need_bucket_mp
         << "  feasible_13x13_BTN=" << need_bucket_btn
         << "\n";
    cout << "samples=" << n_samples
         << "  seed_base=" << base_seed
         << "  time_s=" << fixed << setprecision(3) << sec
         << "  samples_per_s=" << fixed << setprecision(0) << (sec > 0 ? static_cast<double>(n_samples) / sec : 0.0)
         << "\n";
    cout << "flop_mismatches=" << mismatch_flop
         << "  hero_card_overlaps=" << overlap_hands
         << "  samples_zero_weight_MP=" << out_of_support_mp
         << "  samples_zero_weight_BTN=" << out_of_support_btn
         << "  samples_in_zero_bucket_MP=" << sample_in_zero_bucket_mp
         << "  samples_in_zero_bucket_BTN=" << sample_in_zero_bucket_btn
         << "  missed_MP_1326=" << missed_mp
         << "  missed_BTN_1326=" << missed_btn
         << "  missed_MP_13x13=" << missed_bucket_mp
         << "  missed_BTN_13x13=" << missed_bucket_btn
         << "\n";
    cout << "  (all of the above counts should be 0)\n";

    if (mismatch_flop != 0 || overlap_hands != 0 || out_of_support_mp != 0 || out_of_support_btn != 0
        || sample_in_zero_bucket_mp != 0 || sample_in_zero_bucket_btn != 0 || missed_mp != 0
        || missed_btn != 0 || missed_bucket_mp != 0 || missed_bucket_btn != 0) {
        return 1;
    }
    return 0;
}
