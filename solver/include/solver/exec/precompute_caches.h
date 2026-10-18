#pragma once

#include "solver/misc_utils/log_utils.h"
#include "solver/round_cards/canonical_cards_cache.h"
#include "solver/round_cards/equity_cache.h"
#include "solver/round_cards/hand_range.h"
#include "hand_data/stage.h"

#include <chrono>
#include <cstdint>
#include <iostream>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

using namespace std;

/// Precomputed lookup tables shared by the training and evaluation execs. Both are filled
/// once from the alive seats' preflop ranges plus the fixed flop, and are immutable
/// afterwards - so every lookup is lock-free and safe to share across threads.

/// Canonical-form ids for every (hand, board) the alive ranges can reach on this flop.
/// Feed the result to CardsClusterKeyDirectCache, then drop it.
inline shared_ptr<SinglePlayerCanonCache> precomputeCanonCache(
    const vector<optional<HandRange>>& deal_ranges,
    const vector<uint8_t>& flop_vec
) {
    vector<HandRange> alive_ranges;
    for (const auto& range : deal_ranges) {
        if (range.has_value()) {
            alive_ranges.push_back(*range);
        }
    }

    auto canon_cache = make_shared<SinglePlayerCanonCache>();
    const auto t0 = chrono::steady_clock::now();
    canon_cache->precompute(alive_ranges, flop_vec);
    const auto t1 = chrono::steady_clock::now();
    cout << "Canonical cache precomputed in ";
    cout << log_utils::formatDouble(chrono::duration<double>(t1 - t0).count(), 3);
    cout << " s" << endl;
    return canon_cache;
}

/// Heads-up first-player equity for flop and turn boards; river equity falls back to
/// EquityCalc per call. Requires exactly two alive seats.
inline shared_ptr<FirstPlayerEquityCache> precomputeEquityCache(
    const vector<optional<HandRange>>& deal_ranges,
    const vector<uint8_t>& flop_vec
) {
    vector<int> alive_seats;
    for (size_t seat = 0; seat < deal_ranges.size(); ++seat) {
        if (deal_ranges[seat].has_value()) {
            alive_seats.push_back(int(seat));
        }
    }
    if (alive_seats.size() != 2) {
        throw runtime_error(
            "precomputeEquityCache: expected exactly two alive player ranges, got "
            + to_string(alive_seats.size())
        );
    }

    auto equity_cache = make_shared<FirstPlayerEquityCache>();
    const auto t0 = chrono::steady_clock::now();
    equity_cache->precompute(
        *deal_ranges[alive_seats[0]],
        *deal_ranges[alive_seats[1]],
        flop_vec,
        Stage::FLOP,
        Stage::TURN
    );
    const auto t1 = chrono::steady_clock::now();
    cout << "Equity cache precomputed in ";
    cout << log_utils::formatDouble(chrono::duration<double>(t1 - t0).count(), 3);
    cout << " s" << endl;
    return equity_cache;
}
