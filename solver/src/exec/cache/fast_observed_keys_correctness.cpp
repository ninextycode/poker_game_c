// Correctness + fast vs slow benchmark for SinglePlayerCanonCache observed-stage keys.
// Usage: cache_fast_observed_keys_correctness_solver_exec [--seed S] [-n N]

#include "hand_data/card.h"
#include "hand_data/hand.h"
#include "round_view/canonical_form_cards.h"
#include "solver/round_cards/canonical_cards_cache.h"
#include "solver/round_cards/card_sampler.h"

#include <CLI/CLI.hpp>

#include <array>
#include <chrono>
#include <functional>
#include <iomanip>
#include <iostream>
#include <optional>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace std;

namespace {

using Clock = chrono::high_resolution_clock;

// Prevent the optimizer from dropping timed work.
uint64_t g_sink = 0;

struct Sample {
    Hand hand;
    vector<uint8_t> board;
};

string formatCards(const vector<uint8_t>& cards) {
    string s;
    for (size_t i = 0; i < cards.size(); ++i) {
        if (i > 0) {
            s += ' ';
        }
        s += Card::cardIndexToString(cards[i]);
    }
    return s.empty() ? "-" : s;
}

string formatPackedKey(uint64_t key, size_t n_cards) {
    ostringstream oss;
    oss << key << " => [" << formatCards(CanonicalFormCards::getCardsById(key, n_cards)) << "]";
    return oss.str();
}

size_t nCardsForObservedStage(size_t stage_idx) {
    return stage_idx == 0 ? 2 : stage_idx + 4;
}

string formatKeyMismatch(
    const Hand& hand,
    const vector<uint8_t>& community_cards,
    const vector<uint64_t>& fast,
    const vector<uint64_t>& slow
) {
    ostringstream oss;
    oss << "key mismatch\n"
        << "  hand=" << hand.toString()
        << " board=[" << formatCards(community_cards) << "]\n";

    const size_t n_stages = max(fast.size(), slow.size());
    for (size_t i = 0; i < n_stages; ++i) {
        const size_t n_cards = nCardsForObservedStage(i);
        oss << "  stage " << i << " (" << n_cards << " cards): ";
        if (i < fast.size()) {
            oss << "fast " << formatPackedKey(fast[i], n_cards);
        } else {
            oss << "fast missing";
        }
        oss << " | ";
        if (i < slow.size()) {
            oss << "slow " << formatPackedKey(slow[i], n_cards);
        } else {
            oss << "slow missing";
        }
        oss << "\n";
    }
    return oss.str();
}

vector<uint64_t> observedStagesSlow(
    const Hand& hand,
    const vector<uint8_t>& community_cards
) {
    vector<uint64_t> keys;
    keys.push_back(SinglePlayerCanonCache::getIntermediateKey(hand, {}));
    for (size_t n = 3; n <= community_cards.size(); ++n) {
        vector<uint8_t> prefix(community_cards.begin(), community_cards.begin() + n);
        keys.push_back(SinglePlayerCanonCache::getIntermediateKey(hand, std::move(prefix)));
    }
    return keys;
}

void checkCase(const Hand& hand, const vector<uint8_t>& community_cards) {
    const SinglePlayerCanonCache::StageValues fast =
        SinglePlayerCanonCache::getIntermKeysObservedStages(hand, community_cards, false);
    const vector<uint64_t> slow = observedStagesSlow(hand, community_cards);
    const vector<uint64_t> fast_vec(fast.observed().begin(), fast.observed().end());

    if (fast_vec != slow) {
        throw runtime_error(formatKeyMismatch(hand, community_cards, fast_vec, slow));
    }

    vector<uint8_t> permuted = community_cards;
    mt19937 rng(hash<string>{}(hand.toString()) ^ community_cards.size());
    shuffle(permuted.begin(), permuted.begin() + 3, rng);
    if (permuted.size() >= 4) {
        shuffle(permuted.begin() + 3, permuted.begin() + 4, rng);
    }
    if (permuted.size() >= 5) {
        shuffle(permuted.begin() + 4, permuted.begin() + 5, rng);
    }
    const SinglePlayerCanonCache::StageValues permuted_fast =
        SinglePlayerCanonCache::getIntermKeysObservedStages(hand, permuted, false);
    const vector<uint64_t> permuted_fast_vec(
        permuted_fast.observed().begin(), permuted_fast.observed().end()
    );
    if (permuted_fast_vec != fast_vec) {
        throw runtime_error(
            "prefix card order changed keys\n"
            + formatKeyMismatch(hand, community_cards, fast_vec, permuted_fast_vec)
            + "  permuted board=[" + formatCards(permuted) + "]\n"
        );
    }
}

vector<Sample> buildSamplePool(CardSampler& sampler, int n_samples) {
    vector<Sample> pool;
    pool.reserve(static_cast<size_t>(n_samples));
    for (int i = 0; i < n_samples; ++i) {
        vector<Hand> hands;
        vector<uint8_t> board;
        sampler.sampleCards(hands, board);
        pool.push_back({hands[0], std::move(board)});
    }
    return pool;
}

double benchFast(const vector<Sample>& pool, int n_iters) {
    const size_t pool_size = pool.size();
    auto t0 = Clock::now();
    for (int i = 0; i < n_iters; ++i) {
        const Sample& sample = pool[static_cast<size_t>(i) % pool_size];
        const SinglePlayerCanonCache::StageValues keys =
            SinglePlayerCanonCache::getIntermKeysObservedStages(
                sample.hand, sample.board, false
            );
        g_sink ^= keys.stage_values[keys.n_observed - 1];
    }
    auto t1 = Clock::now();
    return chrono::duration<double>(t1 - t0).count();
}

double benchSlow(const vector<Sample>& pool, int n_iters) {
    const size_t pool_size = pool.size();
    auto t0 = Clock::now();
    for (int i = 0; i < n_iters; ++i) {
        const Sample& sample = pool[static_cast<size_t>(i) % pool_size];
        const vector<uint64_t> keys = observedStagesSlow(sample.hand, sample.board);
        g_sink ^= keys.back();
    }
    auto t1 = Clock::now();
    return chrono::duration<double>(t1 - t0).count();
}

void runBenchmark(const vector<Sample>& pool, int bench_iters) {
    constexpr int k_warmup_iters = 10000;

    benchFast(pool, k_warmup_iters);
    benchSlow(pool, k_warmup_iters);

    const double fast_sec = benchFast(pool, bench_iters);
    const double slow_sec = benchSlow(pool, bench_iters);

    const double fast_ns = fast_sec * 1e9 / bench_iters;
    const double slow_ns = slow_sec * 1e9 / bench_iters;

    cout << fixed << setprecision(3);
    cout << "Benchmark (" << bench_iters << " calls, pool size " << pool.size() << "):\n";
    cout << "  fast getIntermKeysObservedStages: "
         << fast_sec << " s  (" << fast_ns << " ns/call)\n";
    cout << "  slow getIntermediateKey prefixes: "
         << slow_sec << " s  (" << slow_ns << " ns/call)\n";
    cout << "  slow / fast: " << (slow_sec / fast_sec) << "x\n";
}

}  // namespace

int main(int argc, char** argv) {
    optional<uint64_t> seed;
    int n_samples = 10000;

    CLI::App app{
        "Check SinglePlayerCanonCache fast observed-stage keys and benchmark fast vs slow"
    };
    app.add_option(
        "--seed",
        seed,
        "CardSampler RNG seed (random if omitted)"
    );
    app.add_option(
        "-n,--samples",
        n_samples,
        "Sample pool size for correctness checks and benchmark"
    )->check(CLI::PositiveNumber);
    CLI11_PARSE(app, argc, argv);

    try {
        const uint64_t sampler_seed = seed.value_or(random_device{}());
        cout << "seed: " << sampler_seed << endl;

        const array<uint8_t, 3> flop{
            Card::cardStringToIndex("As"),
            Card::cardStringToIndex("Kh"),
            Card::cardStringToIndex("7c"),
        };

        CardSampler sampler(1, sampler_seed);
        sampler.freezeFlop(flop);
        const vector<Sample> pool = buildSamplePool(sampler, n_samples);

        for (const Sample& sample : pool) {
            checkCase(sample.hand, sample.board);
        }

        cout << "OK: " << n_samples << " cases — fast keys match slow path\n";

        constexpr int k_bench_iters = 1'000'000;
        runBenchmark(pool, k_bench_iters);

        return 0;
    } catch (const exception& e) {
        cerr << "FAIL: " << e.what() << endl;
        return 1;
    }
}
