// Benchmark CanonicalFormCards with a 64-bit key (uint64_t) vs a 128-bit key
// (unsigned __int128) to see the cost of widening the packed card id.
//
// Usage: canonical_benchmark_key_width_solver_exec [-n RUNS]
//   -n / --runs : iterations per function per key width (default 10000)

#include "hand_data/hand.h"
#include "round_view/canonical_form_cards.h"
#include "solver/round_cards/card_sampler.h"

#include <CLI/CLI.hpp>

#include <chrono>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <vector>

using namespace std;

namespace {

using Clock = chrono::high_resolution_clock;

// Externally observed (printed) so the optimizer cannot drop the timed work.
uint64_t g_sink = 0;

struct Sample {
    vector<Hand> hands;       // 2 players
    vector<uint8_t> board;    // 5 community cards
    vector<uint8_t> flat2;    // one hand
    vector<uint8_t> flat5;    // hand + flop
    vector<uint8_t> flat6;    // hand + flop + turn
    vector<uint8_t> flat7;    // hand + flop + turn + river
};

vector<Sample> build_pool(size_t pool_size, uint64_t seed) {
    vector<Sample> pool(pool_size);
    for (size_t i = 0; i < pool_size; ++i) {
        CardSampler sampler(2, seed + i);
        Sample& s = pool[i];
        sampler.sampleCards(s.hands, s.board);

        const Hand& h = s.hands[0];
        s.flat2 = {h[0], h[1]};
        s.flat5 = {h[0], h[1], s.board[0], s.board[1], s.board[2]};
        s.flat6 = {h[0], h[1], s.board[0], s.board[1], s.board[2], s.board[3]};
        s.flat7 = {h[0], h[1], s.board[0], s.board[1], s.board[2], s.board[3], s.board[4]};
    }
    return pool;
}

template<typename Fn>
double time_loop(uint64_t runs, Fn&& fn) {
    auto t0 = Clock::now();
    for (uint64_t r = 0; r < runs; ++r) {
        fn(r);
    }
    auto t1 = Clock::now();
    return chrono::duration<double>(t1 - t0).count();
}

struct Timings {
    double hb_dependent = 0;
    double hb_independent = 0;
    double cards_dependent = 0;
    double cards_independent = 0;
    double card_blocks = 0;
    double cards_form_id = 0;
};

template<typename IDType>
Timings run_bench(uint64_t runs, const vector<Sample>& pool) {
    using C = CanonicalFormCardsT<IDType>;
    using FT = typename C::CanonicalFormType;

    const size_t n = pool.size();
    const vector<int> block_starts = {0, 2, 5, 6, 7};
    Timings t;

    t.hb_dependent = time_loop(runs, [&](uint64_t r) {
        const Sample& s = pool[r % n];
        auto out = C::handsAndBoardToCanonical(s.hands, s.board, FT::STAGE_DEPENDENT);
        g_sink += static_cast<uint64_t>(out.form_id) + out.community_cards.size();
    });

    t.hb_independent = time_loop(runs, [&](uint64_t r) {
        const Sample& s = pool[r % n];
        auto out = C::handsAndBoardToCanonical(s.hands, s.board, FT::STAGE_INDEPENDENT);
        g_sink += static_cast<uint64_t>(out.form_id) + out.community_cards.size();
    });

    t.cards_dependent = time_loop(runs, [&](uint64_t r) {
        const Sample& s = pool[r % n];
        auto out = C::cardsToCanonicalForm(s.flat7, FT::STAGE_DEPENDENT);
        g_sink += out[0] + out.size();
    });

    t.cards_independent = time_loop(runs, [&](uint64_t r) {
        const Sample& s = pool[r % n];
        auto out = C::cardsToCanonicalForm(s.flat7, FT::STAGE_INDEPENDENT);
        g_sink += out[0] + out.size();
    });

    t.card_blocks = time_loop(runs, [&](uint64_t r) {
        const Sample& s = pool[r % n];
        auto out = C::cardBlocksToCanonicalForm(s.flat7, block_starts);
        g_sink += out[0] + out.size();
    });

    t.cards_form_id = time_loop(runs, [&](uint64_t r) {
        const Sample& s = pool[r % n];
        IDType id = C::getCardsFormId(s.flat7.data(), s.flat7.size());
        g_sink += static_cast<uint64_t>(id);
    });

    return t;
}

void print_row(const string& name, double t64, double t128, uint64_t runs) {
    const double ns64 = t64 * 1e9 / static_cast<double>(runs);
    const double ns128 = t128 * 1e9 / static_cast<double>(runs);
    const double ratio = ns64 > 0 ? ns128 / ns64 : 0.0;
    cout << left << setw(34) << name << right
         << setw(12) << fixed << setprecision(2) << ns64
         << setw(12) << ns128
         << setw(10) << setprecision(3) << ratio << '\n';
}

}  // namespace

int main(int argc, char** argv) {
    uint64_t runs = 10'000;

    CLI::App app{"Benchmark CanonicalFormCards: 64-bit vs 128-bit packed key"};
    app.add_option("-n,--runs", runs, "Iterations per function per key width")->default_val(10'000);
    CLI11_PARSE(app, argc, argv);

    if (runs == 0) {
        cerr << "runs must be > 0\n";
        return 2;
    }

    const uint64_t seed = 0xC0FFEEULL;
    const size_t pool_size = min<uint64_t>(runs, 2048);
    const vector<Sample> pool = build_pool(pool_size, seed);

    // Warm up to fault in pages / caches before timing.
    (void)run_bench<uint64_t>(min<uint64_t>(runs, 256), pool);
    (void)run_bench<unsigned __int128>(min<uint64_t>(runs, 256), pool);

    const Timings t64 = run_bench<uint64_t>(runs, pool);
    const Timings t128 = run_bench<unsigned __int128>(runs, pool);

    cout << "runs=" << runs << " pool=" << pool_size << " (ns/op)\n\n";
    cout << left << setw(34) << "function" << right
         << setw(12) << "uint64" << setw(12) << "uint128" << setw(10) << "x128/64" << '\n';
    cout << string(68, '-') << '\n';
    print_row("handsAndBoardToCanonical(dep)", t64.hb_dependent, t128.hb_dependent, runs);
    print_row("handsAndBoardToCanonical(indep)", t64.hb_independent, t128.hb_independent, runs);
    print_row("cardsToCanonicalForm(dep)", t64.cards_dependent, t128.cards_dependent, runs);
    print_row("cardsToCanonicalForm(indep)", t64.cards_independent, t128.cards_independent, runs);
    print_row("cardBlocksToCanonicalForm", t64.card_blocks, t128.card_blocks, runs);
    print_row("getCardsFormId", t64.cards_form_id, t128.cards_form_id, runs);

    cout << "\nsink=" << g_sink << '\n';
    return 0;
}
