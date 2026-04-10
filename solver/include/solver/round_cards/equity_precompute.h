#pragma once

#include "hand_data/hand.h"
#include "include/pthash.hpp"

#include <cstdint>
#include <filesystem>
#include <vector>

class EquityPrecompute {
public:
    /** 128-bit hashes match `compute_mph_data` / PTHash rule for n > 2^30 keys. */
    struct MurmurU128Key {
        typedef pthash::hash128 hash_type;
        static hash_type hash(std::uint64_t const& id, std::uint64_t seed) {
            return pthash::murmurhash2_128::hash(id, seed);
        }
    };

    using EquityMph = pthash::single_phf<MurmurU128Key, pthash::dictionary_dictionary, true>;

    /** Load `folder/mph.bin` and `folder/flat_equity.bin` (FLEQTBL1). Keys are full `getCardsFormId` values. */
    static EquityPrecompute load(std::filesystem::path const& folder);

    EquityPrecompute(std::vector<float>&& flat_equities, EquityMph&& mph);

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
        std::vector<std::uint8_t> const& community_cards
    ) const;

private:
    std::vector<float> flat_equity_;
    EquityMph mph_;
};
