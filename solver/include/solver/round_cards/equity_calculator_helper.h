#pragma once

#include "hand_data/hand.h"
#include "hand_data/stage.h"
#include "solver/round_cards/equity_precompute.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <gtl/phmap_utils.hpp>
#include <mutex>
#include <optional>
#include <unordered_map>
#include <vector>

using namespace std;

/**
 * Hash for fixed-size card packs: gtl::Hash each byte, combine with gtl::HashState (no initial
 * merge with container length; contrast `HandTupleVectorHash` which seeds with vector size).
 */
template <size_t K>
struct EquityPackedCardsHash {
    size_t operator()(const array<uint8_t, K>& a) const noexcept {
        static_assert(K > 0);
        size_t h = gtl::Hash<uint8_t>{}(a[0]);
        for (size_t i = 1; i < K; ++i) {
            h = gtl::HashState::combine(h, gtl::Hash<uint8_t>{}(a[i]));
        }
        return h;
    }
};

/**
 * River: HandEvaluator. Preflop / flop / turn: optional `EquityPrecompute` per street (separate
 * directories); if missing for that street, ompeval with HU canonical pack in a street-specific
 * cache (array keys + `EquityPackedCardsHash`).
 */
class EquityCalculatorHelper {
public:
    struct Config {
        /** mph.bin + flat_equity.bin for HU flop (3-card board). */
        optional<std::filesystem::path> flop_equity_precompute_dir = std::filesystem::path{"data/flop_equity"};
        /** mph.bin + flat_equity.bin for HU turn (4-card board). Leave unset until data exists. */
        optional<std::filesystem::path> turn_equity_precompute_dir = std::nullopt;
        bool enable_ompeval_equity_cache = true;
    };

    EquityCalculatorHelper();
    explicit EquityCalculatorHelper(Config cfg);

    bool hasFlopPrecompute() const { return flop_precomp_.has_value(); }
    bool hasTurnPrecompute() const { return turn_precomp_.has_value(); }

    vector<double> calculateEquity(
        Stage stage,
        const vector<Hand>& hands,
        const array<uint8_t, 5>& community_cards
    ) const;

private:
    static constexpr size_t kPreflopPack = 4;
    static constexpr size_t kFlopPack = 4 + 3;
    static constexpr size_t kTurnPack = 4 + 4;

    static vector<double> riverEquityFromHandEvaluator(
        const vector<Hand>& hands,
        const array<uint8_t, 5>& community_cards
    );

    vector<double> runOmpevalEquity(
        Stage stage,
        const vector<Hand>& hands,
        const array<uint8_t, 5>& community_cards
    ) const;

    Config cfg_;
    optional<EquityPrecomputeF32> flop_precomp_;
    optional<EquityPrecomputeF32> turn_precomp_;
    mutable mutex preflop_cache_mu_;
    mutable mutex flop_cache_mu_;
    mutable mutex turn_cache_mu_;
    mutable unordered_map<array<uint8_t, kPreflopPack>, vector<double>, EquityPackedCardsHash<kPreflopPack>>
        preflop_equity_cache_;
    mutable unordered_map<array<uint8_t, kFlopPack>, vector<double>, EquityPackedCardsHash<kFlopPack>>
        flop_equity_cache_;
    mutable unordered_map<array<uint8_t, kTurnPack>, vector<double>, EquityPackedCardsHash<kTurnPack>>
        turn_equity_cache_;
};
