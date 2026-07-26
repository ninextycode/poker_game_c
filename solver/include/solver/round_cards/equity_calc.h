#pragma once

#include "hand_data/hand.h"
#include "ompeval/EquityCalculator.h"
#include "ompeval/HandEvaluator.h"
#include "solver/round_cards/equity_precompute.h"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <vector>

using namespace std;

class EquityCalc {
public:
    static void initialize(
        optional<filesystem::path> preflop_equity_precompute = nullopt,
        optional<filesystem::path> flop_equity_precompute = nullopt,
        optional<filesystem::path> turn_equity_precompute = nullopt
    );

    /**
     * Convenience: load precomputed HU equity tables from a single root directory.
     * For each street name below, if `<root>/<name>/` exists and contains `mph.bin`, that folder is
     * passed to `EquityPrecompute<uint16_t>::load` (expects `flat_equity_u16.bin` + `mph.bin`).
     * Missing streets are passed as `nullopt` to `initialize`.
     *
     * Expected layout:
     *   `<root>/preflop_mph_data/` — optional
     *   `<root>/flop_mph_data/`    — optional
     *   `<root>/turn_mph_data/`    — optional (skipped when `skip_turn` is true)
     *
     * @param skip_turn When true, `turn_mph_data` is never loaded (saves startup time).
     */
    static void initializeDataFolder(
        const filesystem::path& root,
        bool skip_turn = false
    );

    static const EquityCalc& instance();
    static const shared_ptr<EquityCalc>& instance_ptr();

    vector<double> getEquity(
        span<const Hand> hands,
        span<const uint8_t> community_cards
    ) const;

    double getEquity(
        span<const Hand> hands,
        span<const uint8_t> community_cards,
        size_t player_index,
        bool is_canonical = false
    ) const;

    void getEquityInto(
        span<const Hand> hands,
        span<const uint8_t> community_cards,
        span<double> output,
        bool is_canonical = false
    ) const;

private:
    EquityCalc(
        optional<filesystem::path> preflop_equity_precompute = nullopt,
        optional<filesystem::path> flop_equity_precompute = nullopt,
        optional<filesystem::path> turn_equity_precompute = nullopt
    );

    vector<double> getEquityPreTurn(
        span<const Hand> hands,
        span<const uint8_t> community_cards
    ) const;

    double getEquityFirstPlayer(
        const Hand& hand_1,
        const Hand& hand_2,
        span<const uint8_t> community_cards,
        bool is_canonical = false
    ) const;

    double getEquityPreflopFirstPlayer(
        const Hand& hand_1, const Hand& hand_2,
        bool is_canonical = false
    ) const;

    double getEquityPreTurnFirstPlayer(
        const Hand& hand_1,
        const Hand& hand_2,
        span<const uint8_t> community_cards
    ) const;

    vector<double> getEquityTurn(
        span<const Hand> hands,
        span<const uint8_t> community_cards
    ) const;

    double getEquityFlopFirstPlayer(
        const Hand& hand_1,
        const Hand& hand_2,
        span<const uint8_t> community_cards,
        bool is_canonical = false
    ) const;

    double getEquityTurnFirstPlayer(
        const Hand& hand_1,
        const Hand& hand_2,
        span<const uint8_t> community_cards,
        bool is_canonical = false
    ) const;

    double getEquityTurnFirstPlayerFallback(
        const Hand& hand_1,
        const Hand& hand_2,
        span<const uint8_t> community_cards
    ) const;

    double getEquityRiverFirstPlayer(
        const Hand& hand_1,
        const Hand& hand_2,
        span<const uint8_t> community_cards
    ) const;

    vector<double> getEquityRiver(
        span<const Hand> hands,
        span<const uint8_t> community_cards
    ) const;

    inline static mutex singleton_mutex_{};
    inline static shared_ptr<EquityCalc> singleton_{};
    // Parallel calls into the singleton that use EquityCalculator would interleave start/wait on it,
    // which its API forbids; thread_local avoids wrapping every enumeration in a process-wide lock
    inline static thread_local ompeval::EquityCalculator equity_calc_;

    ompeval::HandEvaluator hand_eval_;

    optional<EquityPrecomputeU16> preflop_precomp_;
    optional<EquityPrecomputeU16> flop_precomp_;
    optional<EquityPrecomputeU16> turn_precomp_;
};

