/**
 * Microbenchmark for RNG helpers declared in solver/include/solver/hollow_mccfr.h
 * (SplitMix64, MinstdRand, MT19937, MT19937_64) and std::visit dispatch as in
 * HollowMCCFR::PlayerMCCFR::sampleAction.
 *
 * Usage:
 *   benchmark_hollow_rng_solver_exec [--count N] [--repeat R] [--seed S] [--no-warmup]
 */

#include "solver/mccfr/hollow_mccfr.h"

#include <CLI/CLI.hpp>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <string>
#include <variant>

using namespace std;
using clk = chrono::steady_clock;

static RNGVariant makeRNG(RNGType type, uint64_t seed) {
    switch (type) {
        case RNGType::SplitMix64:
            return rng::SplitMix64{seed};
        case RNGType::MinstdRand:
            return rng::MinstdRand{seed};
        case RNGType::MT19937:
            return rng::MT19937{seed};
        case RNGType::MT19937_64:
            return rng::MT19937_64{seed};
    }
    return rng::SplitMix64{seed};
}

static const char* rngName(RNGType t) {
    switch (t) {
        case RNGType::SplitMix64:
            return "SplitMix64";
        case RNGType::MinstdRand:
            return "MinstdRand";
        case RNGType::MT19937:
            return "MT19937";
        case RNGType::MT19937_64:
            return "MT19937_64";
    }
    return "?";
}

template <typename Rng>
static double consumeUniform01(Rng& r, size_t count) {
    volatile double sink = 0;
    for (size_t i = 0; i < count; ++i) {
        sink += r.uniform01();
    }
    return static_cast<double>(sink);
}

static double benchDirect(RNGType type, uint64_t seed, size_t count) {
    switch (type) {
        case RNGType::SplitMix64: {
            rng::SplitMix64 r(seed);
            return consumeUniform01(r, count);
        }
        case RNGType::MinstdRand: {
            rng::MinstdRand r(seed);
            return consumeUniform01(r, count);
        }
        case RNGType::MT19937: {
            rng::MT19937 r(seed);
            return consumeUniform01(r, count);
        }
        case RNGType::MT19937_64: {
            rng::MT19937_64 r(seed);
            return consumeUniform01(r, count);
        }
    }
    rng::SplitMix64 r(seed);
    return consumeUniform01(r, count);
}

static double benchVariantVisit(RNGType type, uint64_t seed, size_t count) {
    RNGVariant v = makeRNG(type, seed);
    volatile double sink = 0;
    for (size_t i = 0; i < count; ++i) {
        const double x = std::visit([](auto& rng) { return rng.uniform01(); }, v);
        sink += x;
    }
    return static_cast<double>(sink);
}

static void runRow(
    const string& label,
    RNGType type,
    uint64_t seed,
    size_t count,
    int repeat,
    bool warmup
) {
    if (warmup) {
        (void)benchDirect(type, seed ^ 0x9e3779b97f4a7c15ULL, min(count, size_t{1u << 20}));
        (void)benchVariantVisit(type, seed ^ 0x9e3779b97f4a7c15ULL, min(count, size_t{1u << 20}));
    }

    double sum_direct = 0;
    double sum_visit = 0;

    for (int r = 0; r < repeat; ++r) {
        auto t0 = clk::now();
        const double chk_d = benchDirect(type, seed + static_cast<uint64_t>(r), count);
        auto t1 = clk::now();
        sum_direct += chrono::duration<double>(t1 - t0).count();

        auto t2 = clk::now();
        const double chk_v = benchVariantVisit(type, seed + static_cast<uint64_t>(r), count);
        auto t3 = clk::now();
        sum_visit += chrono::duration<double>(t3 - t2).count();

        // Keep outputs dependent on work so the loops are not optimized away.
        if (chk_d != chk_v) {
            cerr << "warning: checksum mismatch " << label << " direct=" << chk_d << " visit=" << chk_v << "\n";
        }
    }

    const double avg_d = sum_direct / repeat;
    const double avg_v = sum_visit / repeat;
    const double ns_per_d = (avg_d / static_cast<double>(count)) * 1e9;
    const double ns_per_v = (avg_v / static_cast<double>(count)) * 1e9;

    cout << fixed << setprecision(3);
    cout << setw(18) << left << label << right;
    cout << "  direct_ns/call=" << setw(10) << ns_per_d;
    cout << "  visit_ns/call=" << setw(10) << ns_per_v;
    cout << "  visit/direct=" << setw(8) << (ns_per_d > 0 ? (ns_per_v / ns_per_d) : 0.0);
    cout << "\n";
}

int main(int argc, char** argv) {
    size_t count = 100'000'000;
    int repeat = 5;
    uint64_t seed = 0xC0FFEEULL;
    bool no_warmup = false;

    CLI::App app{"Benchmark hollow_mccfr RNG uniform01()"};
    app.add_option("-c,--count", count, "Calls to uniform01() per timed iteration")->check(CLI::PositiveNumber);
    app.add_option("-r,--repeat", repeat, "Timed repetitions (averaged)")->check(CLI::PositiveNumber);
    app.add_option("-s,--seed", seed, "Base seed (offset per repetition)");
    app.add_flag("--no-warmup", no_warmup, "Skip short warmup loops");

    CLI11_PARSE(app, argc, argv);

    const bool warmup = !no_warmup;

    cout << fixed << setprecision(3);
    cout << "hollow_mccfr RNG microbenchmark\n";
    cout << "count=" << count << " repeat=" << repeat << " seed=0x" << hex << seed << dec
         << " warmup=" << (warmup ? "yes" : "no") << "\n";
    cout << "(visit_* uses std::visit like sampleAction; ratios near 1.0 mean little variant overhead)\n";

    const RNGType types[] = {
        RNGType::SplitMix64,
        RNGType::MinstdRand,
        RNGType::MT19937,
        RNGType::MT19937_64,
    };

    for (RNGType t : types) {
        runRow(rngName(t), t, seed, count, repeat, warmup);
    }

    return 0;
}
