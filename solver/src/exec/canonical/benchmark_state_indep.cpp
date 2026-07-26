// Compare generic block-loop vs fast-path canonical form transforms.
//
// Usage: canonical_benchmark_state_indep_solver_exec [-n RUNS]
//   -n / --runs : samples per card count; used for both correctness and timing (default 100000)

#include "hand_data/hand.h"
#include "community_cards.h"
#include "round_view/canonical_form_cards.h"
#include "solver/round_cards/card_sampler.h"

#include <CLI/CLI.hpp>

#include <array>
#include <chrono>
#include <cstdint>
#include <functional>
#include <iomanip>
#include <iostream>
#include <random>
#include <span>
#include <vector>

using namespace std;

namespace {

using C = CanonicalFormCardsT<uint64_t>;
using FT = C::CanonicalFormType;

using Clock = chrono::high_resolution_clock;
using FastPathFn = function<HandAndCommunityCards(span<const uint8_t>)>;

uint64_t g_sink = 0;

struct Sample {
    array<uint8_t, 2> flat2{};
    array<uint8_t, 5> flat5{};
    array<uint8_t, 6> flat6{};
    array<uint8_t, 7> flat7{};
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

span<const uint8_t> cards_for_size(const Sample& s, size_t card_count) {
    switch (card_count) {
        case 2: return span<const uint8_t>(s.flat2.data(), 2);
        case 5: return span<const uint8_t>(s.flat5.data(), 5);
        case 6: return span<const uint8_t>(s.flat6.data(), 6);
        case 7: return span<const uint8_t>(s.flat7.data(), 7);
        default: throw invalid_argument("unsupported card count");
    }
}

HandAndCommunityCards block_loop(span<const uint8_t> cards, FT form_type) {
    return C::cardsToCanonicalFormGenericBlockLoop(cards, form_type);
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
    double ns_block_loop = 0;
    double ns_fast_path = 0;
    uint64_t mismatches = 0;
};

CardCountResult run_card_count(
    size_t card_count,
    uint64_t runs,
    const vector<Sample>& pool,
    FT form_type,
    FastPathFn fast_path
) {
    vector<HandAndCommunityCards> block_out(runs);
    vector<HandAndCommunityCards> fast_out(runs);

    const double t_block_loop = time_loop(runs, [&](uint64_t r) {
        block_out[r] = block_loop(cards_for_size(pool[r], card_count), form_type);
        g_sink += block_out[r][0] + block_out[r].size();
    });

    const double t_fast_path = time_loop(runs, [&](uint64_t r) {
        fast_out[r] = fast_path(cards_for_size(pool[r], card_count));
        g_sink += fast_out[r][0] + fast_out[r].size();
    });

    uint64_t mismatches = 0;
    for (uint64_t r = 0; r < runs; ++r) {
        if (block_out[r] != fast_out[r]) {
            if (mismatches < 5) {
                const span<const uint8_t> input = cards_for_size(pool[r], card_count);
                cerr << "mismatch form=" << static_cast<int>(form_type)
                     << " cards=" << card_count << " sample=" << r << '\n';
                cerr << "  input:      ";
                for (uint8_t c : input) {
                    cerr << int(c) << ' ';
                }
                cerr << '\n';
                cerr << "  block_loop: ";
                for (uint8_t c : block_out[r].span()) {
                    cerr << int(c) << ' ';
                }
                cerr << '\n';
                cerr << "  fast_path:  ";
                for (uint8_t c : fast_out[r].span()) {
                    cerr << int(c) << ' ';
                }
                cerr << '\n';
            }
            ++mismatches;
        }
    }

    CardCountResult result;
    result.ns_block_loop = t_block_loop * 1e9 / static_cast<double>(runs);
    result.ns_fast_path = t_fast_path * 1e9 / static_cast<double>(runs);
    result.mismatches = mismatches;
    return result;
}

bool run_form_benchmark(
    uint64_t runs,
    const vector<Sample>& pool,
    const char* label,
    FT form_type,
    FastPathFn fast_path
) {
    cout << label << " (ns/op)\n";
    cout << left << setw(10) << "cards"
         << right << setw(14) << "block_loop"
         << setw(14) << "fast_path"
         << setw(12) << "speedup"
         << setw(14) << "mismatches" << '\n';
    cout << string(64, '-') << '\n';

    uint64_t total_mismatches = 0;
    for (size_t card_count : {2u, 5u, 6u, 7u}) {
        const CardCountResult result = run_card_count(
            card_count, runs, pool, form_type, fast_path
        );
        total_mismatches += result.mismatches;

        const double speedup = result.ns_fast_path > 0
            ? result.ns_block_loop / result.ns_fast_path
            : 0.0;

        cout << left << setw(10) << card_count
             << right << fixed << setprecision(2)
             << setw(14) << result.ns_block_loop
             << setw(14) << result.ns_fast_path
             << setprecision(3) << setw(12) << speedup
             << setw(14) << result.mismatches << '\n';
    }

    const uint64_t total = runs * 4;
    cout << "correctness: " << (total - total_mismatches) << '/' << total << " passed";
    if (total_mismatches != 0) {
        cout << " (" << total_mismatches << " mismatches)";
    }
    cout << "\n\n";
    return total_mismatches == 0;
}

bool run_benchmark(uint64_t runs) {
    const vector<Sample> pool = build_pool(static_cast<size_t>(runs));

    cout << "runs=" << runs << " per card count per form\n\n";

    const bool indep_ok = run_form_benchmark(
        runs,
        pool,
        "STAGE_INDEPENDENT",
        FT::STAGE_INDEPENDENT,
        [](span<const uint8_t> cards) {
            return C::cardsToCanonicalFormStageIndependent(cards);
        }
    );

    const bool dep_ok = run_form_benchmark(
        runs,
        pool,
        "STAGE_DEPENDENT",
        FT::STAGE_DEPENDENT,
        [](span<const uint8_t> cards) {
            return C::cardsToCanonicalFormStageDependent(cards);
        }
    );

    cout << "sink=" << g_sink << '\n';
    return indep_ok && dep_ok;
}

}  // namespace

int main(int argc, char** argv) {
    uint64_t runs = 100'000;

    CLI::App app{
        "Benchmark canonical form: generic block-loop vs fast path (stage indep + stage dep)"
    };
    app.add_option("-n,--runs", runs, "Samples per card count (correctness + timing)")->default_val(10000);
    CLI11_PARSE(app, argc, argv);

    if (runs == 0) {
        cerr << "runs must be > 0\n";
        return 2;
    }

    return run_benchmark(runs) ? 0 : 1;
}
