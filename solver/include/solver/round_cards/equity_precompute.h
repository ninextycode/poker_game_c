#pragma once

#include "hand_data/hand.h"
#include "include/pthash.hpp"

#include <concepts>
#include <cstdint>
#include <filesystem>
#include <span>
#include <type_traits>
#include <vector>

#include <stdfloat>

using namespace std;

template <class T>
concept FloatType = same_as<T, float> || same_as<T, _Float16> || same_as<T, uint16_t>;

/**
 * Heads-up equity table: mph.bin (PTHash) + flat equity (FLEQTBL1).
 * @tparam F `float` loads `flat_equity_f32.bin` (f32 payload). `_Float16` uses `flat_equity_f16.bin` (f16 payload).
 * `uint16_t` uses `flat_equity_u16.bin` (u16 payload: value / UINT16_MAX recovers ~equity).
 *
 * Default float32 storage: `EquityPrecomputeF32`. Half precision: `EquityPrecomputeF16`. Quantized u16: `EquityPrecomputeU16`.
 */
template <FloatType F = float>
class EquityPrecompute {
public:
    /** 128-bit hashes match `compute_mph_data` / PTHash rule for n > 2^30 keys. */
    struct MurmurU128Key {
        using hash_type = pthash::hash128;
        static hash_type hash(uint64_t const& id, uint64_t seed) {
            return pthash::murmurhash2_128::hash(id, seed);
        }
    };

    using EquityMph = pthash::single_phf<MurmurU128Key, pthash::dictionary_dictionary, true>;

    /** Load `folder/mph.bin` + flat table: `flat_equity_f32.bin`, `flat_equity_f16.bin`, or `flat_equity_u16.bin` per `F`. */
    static EquityPrecompute load(filesystem::path const& folder);

    EquityPrecompute(vector<F>&& flat_equities, EquityMph&& mph);

    EquityPrecompute(EquityPrecompute const&) = delete;
    EquityPrecompute& operator=(EquityPrecompute const&) = delete;
    EquityPrecompute(EquityPrecompute&&) noexcept = default;
    EquityPrecompute& operator=(EquityPrecompute&&) noexcept = default;
    ~EquityPrecompute() = default;

    /**
     * Heads-up equity for logical hand0 vs hand1; `community_cards` is three flop cards or four flop+turn.
     * If `is_canonical`, `hand0` / `hand1` / `community_cards` are already STAGE_INDEPENDENT canonical (table keys);
     * no relabeling or player swap is applied.
     */
    float getFirstPlayerEquity(
        Hand const& hand0,
        Hand const& hand1,
        span<const uint8_t> community_cards,
        bool is_canonical = false
    ) const;

    size_t size() const noexcept { return flat_equity_.size(); }

private:
    vector<F> flat_equity_;
    EquityMph mph_;
};

using EquityPrecomputeF32 = EquityPrecompute<float>;
using EquityPrecomputeF16 = EquityPrecompute<_Float16>;
using EquityPrecomputeU16 = EquityPrecompute<uint16_t>;

#include "solver/round_cards/equity_precompute.hpp"
