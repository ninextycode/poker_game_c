// Compare generic vs specialized stage-independent canonical form transforms.
//
// Usage: canonical_benchmark_state_indep_solver_exec [-n RUNS]
//   -n / --runs : samples per card count; used for both correctness and timing (default 100000)

#include "hand_data/hand.h"
#include "round_view/canonical_form_cards.h"
#include "solver/round_cards/card_sampler.h"

#include <CLI/CLI.hpp>

#include <chrono>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <random>
#include <vector>

using namespace std;

namespace {

using C = CanonicalFormCardsT<uint64_t>;
using FT = C::CanonicalFormType;

using Clock = chrono::high_resolution_clock;

uint64_t g_sink = 0;

struct Sample {
    vector<uint8_t> flat2;
    vector<uint8_t> flat5;
    vector<uint8_t> flat6;
    vector<uint8_t> flat7;
};

vector<Sample> build_pool(size_t pool_size) {
    const uint64_t seed = random_device{}();
    vector<Sample> pool(pool_size);
    for (size_t i = 0; i < pool_size; ++i) {
        CardSampler sampler(1, seed + i);
        vector<Hand> hands;
        vector<uint8_t> board;
        sampler.sampleCards(hands, board);

        const Hand& h = hands[0];
        Sample& s = pool[i];
        s.flat2 = {h[0], h[1]};
        s.flat5 = {h[0], h[1], board[0], board[1], board[2]};
        s.flat6 = {h[0], h[1], board[0], board[1], board[2], board[3]};
        s.flat7 = {h[0], h[1], board[0], board[1], board[2], board[3], board[4]};
    }
    return pool;
}

const vector<uint8_t>& cards_for_size(const Sample& s, size_t card_count) {
    switch (card_count) {
        case 2: return s.flat2;
        case 5: return s.flat5;
        case 6: return s.flat6;
        case 7: return s.flat7;
        default: throw invalid_argument("unsupported card count");
    }
}

vector<uint8_t> generic_stage_independent(const vector<uint8_t>& cards) {
    return C::cardsToCanonicalForm(cards, FT::STAGE_INDEPENDENT);
}

vector<uint8_t> specialized_stage_independent(vector<uint8_t> cards) {
    return C::cardsToCanonicalFormStageIndependent(std::move(cards));
}

template<typename Fn>
double time_loop(uint64_t runs, Fn&& fn) {
    const auto t0 = Clock::now();
    for (uint64_t r = 0; r < runs; ++r) {
        fn(r);
    }
    const auto t1 = Clock::now();
    return chrono::duration<double>(t1 - t0).count();
}

struct CardCountResult {
    double ns_generic = 0;
    double ns_specialized = 0;
    uint64_t mismatches = 0;
};

CardCountResult run_card_count(
    size_t card_count,
    uint64_t runs,
    const vector<Sample>& pool
) {
    vector<vector<uint8_t>> generic_out(runs);
    vector<vector<uint8_t>> specialized_out(runs);

    const double t_generic = time_loop(runs, [&](uint64_t r) {
        generic_out[r] = generic_stage_independent(cards_for_size(pool[r], card_count));
        g_sink += generic_out[r][0] + generic_out[r].size();
    });

    const double t_specialized = time_loop(runs, [&](uint64_t r) {
        specialized_out[r] = specialized_stage_independent(cards_for_size(pool[r], card_count));
        g_sink += specialized_out[r][0] + specialized_out[r].size();
    });

    uint64_t mismatches = 0;
    for (uint64_t r = 0; r < runs; ++r) {
        if (generic_out[r] != specialized_out[r]) {
            if (mismatches < 5) {
                const vector<uint8_t>& input = cards_for_size(pool[r], card_count);
                cerr << "mismatch cards=" << card_count << " sample=" << r << '\n';
                cerr << "  input:       ";
                for (uint8_t c : input) {
                    cerr << int(c) << ' ';
                }
                cerr << '\n';
                cerr << "  generic:     ";
                for (uint8_t c : generic_out[r]) {
                    cerr << int(c) << ' ';
                }
                cerr << '\n';
                cerr << "  specialized: ";
                for (uint8_t c : specialized_out[r]) {
                    cerr << int(c) << ' ';
                }
                cerr << '\n';
            }
            ++mismatches;
        }
    }

    CardCountResult result;
    result.ns_generic = t_generic * 1e9 / static_cast<double>(runs);
    result.ns_specialized = t_specialized * 1e9 / static_cast<double>(runs);
    result.mismatches = mismatches;
    return result;
}

bool run_benchmark(uint64_t runs) {
    const vector<Sample> pool = build_pool(static_cast<size_t>(runs));

    cout << "runs=" << runs << " (ns/op)\n\n";
    cout << left << setw(10) << "cards"
         << right << setw(14) << "generic(ns)"
         << setw(14) << "special(ns)"
         << setw(12) << "speedup"
         << setw(14) << "mismatches" << '\n';
    cout << string(64, '-') << '\n';

    uint64_t total_mismatches = 0;
    for (size_t card_count : {2u, 5u, 6u, 7u}) {
        const CardCountResult result = run_card_count(card_count, runs, pool);
        total_mismatches += result.mismatches;

        const double speedup = result.ns_specialized > 0
            ? result.ns_generic / result.ns_specialized
            : 0.0;

        cout << left << setw(10) << card_count
             << right << fixed << setprecision(2)
             << setw(14) << result.ns_generic
             << setw(14) << result.ns_specialized
             << setprecision(3) << setw(12) << speedup
             << setw(14) << result.mismatches << '\n';
    }

    const uint64_t total = runs * 4;
    cout << "\ncorrectness: " << (total - total_mismatches) << '/' << total << " passed";
    if (total_mismatches != 0) {
        cout << " (" << total_mismatches << " mismatches)";
    }
    cout << "\nsink=" << g_sink << '\n';
    return total_mismatches == 0;
}

}  // namespace

int main(int argc, char** argv) {
    uint64_t runs = 100'000;

    CLI::App app{"Benchmark stage-independent canonical form: generic vs specialized"};
    app.add_option("-n,--runs", runs, "Samples per card count (correctness + timing)")->default_val(10000);
    CLI11_PARSE(app, argc, argv);

    if (runs == 0) {
        cerr << "runs must be > 0\n";
        return 2;
    }

    return run_benchmark(runs) ? 0 : 1;
}
