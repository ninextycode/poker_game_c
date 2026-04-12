#pragma once

#include "hand_data/hand.h"
#include "include/pthash.hpp"

#include <concepts>
#include <cstdint>
#include <filesystem>
#include <type_traits>
#include <vector>

#include <stdfloat>

using namespace std;

template <class T>
concept FloatType = same_as<T, float> || same_as<T, _Float16>;

/**
 * Heads-up equity table: mph.bin (PTHash) + flat equity (FLEQTBL1).
 * @tparam F `float` loads `flat_equity.bin` (f32 payload). `_Float16` requires `flat_equity_f16.bin` (f16 payload).
 *
 * Default float32 storage: `EquityPrecomputeF32`. Half precision: `EquityPrecomputeF16`.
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

    /** Load `folder/mph.bin` + `flat_equity.bin` (F32) or `flat_equity_f16.bin` (F16 only). */
    static EquityPrecompute load(filesystem::path const& folder);

    EquityPrecompute(vector<F>&& flat_equities, EquityMph&& mph);

    EquityPrecompute(EquityPrecompute const&) = delete;
    EquityPrecompute& operator=(EquityPrecompute const&) = delete;
    EquityPrecompute(EquityPrecompute&&) noexcept = default;
    EquityPrecompute& operator=(EquityPrecompute&&) noexcept = default;
    ~EquityPrecompute() = default;

    /**
     * Heads-up equity for logical hand0 vs hand1; `community_cards` is three flop cards or four flop+turn.
     */
    float getFirstPlayerEquity(
        Hand const& hand0,
        Hand const& hand1,
        vector<uint8_t> const& community_cards
    ) const;

    size_t size() const noexcept { return flat_equity_.size(); }

private:
    vector<F> flat_equity_;
    EquityMph mph_;
};

using EquityPrecomputeF32 = EquityPrecompute<float>;
using EquityPrecomputeF16 = EquityPrecompute<_Float16>;

#include "solver/round_cards/equity_precompute.hpp"
