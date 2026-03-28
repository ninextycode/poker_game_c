#pragma once

#include <cstdint>
#include <random>

using namespace std;

namespace rng {

struct SplitMix64 {
    uint64_t state;
    explicit SplitMix64(uint64_t seed) : state(seed) {}
    double uniform01() {
        uint64_t z = (state += 0x9e3779b97f4a7c15ULL);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
        z ^= (z >> 31);
        return (z >> 11) * 0x1.0p-53;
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

} // namespace rng
    