#pragma once

#include <array>
#include <cstdint>
#include <random>
#include <optional>


using namespace std;

namespace rng {

class SplitMix64 {
public:
    SplitMix64() : 
        state_(generateState(random_device{}())) 
    {}

    explicit SplitMix64(optional<uint64_t> seed) : 
        state_(generateState(seed.has_value() ? *seed : random_device{}())) 
    {}

    explicit SplitMix64(uint64_t seed) : 
        state_(generateState(seed)) 
    {}

    double uniform01() {
        uint64_t z = uniform64();
        return (z >> 11) * 0x1.0p-53;
    }

    uint64_t uniform64() {
        uint64_t z = (state_ += 0x9e3779b97f4a7c15ULL);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
        z ^= (z >> 31);
        return z;
    }

    /**
     * Uniform integer in [0, n). Lemire multiply-shift: one 64x64->128
     * multiply, no rejection loop. Bias is < n / 2^64 — for small n
     * (e.g. n <= 52) that's ~3e-18, negligible.
     */
    uint64_t uniformUint(uint64_t n) {
        return uint64_t((__uint128_t(uniform64()) * n) >> 64);
    }

private:
    uint64_t state_;

    static uint64_t generateState(uint64_t seed) {
        std::seed_seq seq{uint32_t(seed), uint32_t(seed >> 32)};
        array<uint32_t, 2> state_data = {0, 0};
        seq.generate(state_data.begin(), state_data.end());
        return uint64_t(state_data[0]) | (uint64_t(state_data[1]) << 32);
    }
};

struct MinstdRand {
    std::minstd_rand gen;
    explicit MinstdRand(uint64_t seed) : gen(static_cast<uint32_t>(seed)) {}
    double uniform01() { return (gen() - 1) * (1.0 / 2147483646.0); }
};

struct MT19937 {
    std::mt19937 gen;
    explicit MT19937(uint64_t seed) : gen(static_cast<uint32_t>(seed)) {}
    double uniform01() { return gen() * (1.0 / 4294967296.0); }
};

struct MT19937_64 {
    std::mt19937_64 gen;
    explicit MT19937_64(uint64_t seed) : gen(seed) {}
    double uniform01() { return (gen() >> 11) * 0x1.0p-53; }
};

/** SplitMix64-style finalizer (same constants as SplitMix64::uniform01 intermediate steps). */
inline uint64_t split_mix64_scalar(uint64_t z) {
    z += UINT64_C(0x9e3779b97f4a7c15);
    z = (z ^ (z >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    z = (z ^ (z >> 27)) * UINT64_C(0x94d049bb133111eb);
    return z ^ (z >> 31);
}

/** Deterministic per-run seed (e.g. CardSampler) from a user base seed and run index. */
inline uint64_t sampler_seed_for_run(uint64_t base_seed, int run) {
    const uint64_t run_u = static_cast<uint64_t>(run);
    const uint64_t tagged =
        base_seed ^ UINT64_C(0x243f6a8885a308d3) ^ (run_u << 32) ^ (run_u * UINT64_C(0xd6e8feb86659fd93));
    return split_mix64_scalar(tagged);
}

} // namespace rng
    