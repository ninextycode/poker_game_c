#include "solver/shared_data/player_equity_store.h"
#include "ompeval/Constants.h"
#include "ompeval/EquityCalculator.h"

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#include "ompeval/HandEvaluator.h"
#include "ompeval/Hand.h"
#pragma GCC diagnostic pop

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {

ompeval::Hand boardFromCommunityFive(const array<uint8_t, 5>& community_cards) {
    ompeval::Hand board(ompeval::Hand::empty());
    for (int i = 0; i < 5; ++i) {
        board += ompeval::Hand(static_cast<unsigned>(community_cards[i]));
    }
    return board;
}

vector<double> showdownEquityForRunout(
    const vector<Hand>& hands,
    const ompeval::Hand& board,
    ompeval::HandEvaluator& eval
) {
    vector<uint16_t> ranks;
    ranks.reserve(hands.size());
    for (const Hand& h : hands) {
        ompeval::Hand full = board
            + ompeval::Hand(static_cast<unsigned>(h[0]))
            + ompeval::Hand(static_cast<unsigned>(h[1]));
        ranks.push_back(eval.evaluate(full));
    }
    const uint16_t best = *max_element(ranks.begin(), ranks.end());
    int n_win = 0;
    for (uint16_t r : ranks) {
        if (r == best) {
            ++n_win;
        }
    }
    const double share = 1.0 / static_cast<double>(n_win);
    vector<double> equity(hands.size());
    for (size_t i = 0; i < hands.size(); ++i) {
        equity[i] = (ranks[i] == best) ? share : 0.0;
    }
    return equity;
}

vector<double> riverEquityFromHandEvaluator(
    const vector<Hand>& hands,
    const array<uint8_t, 5>& community_cards
) {
    const ompeval::Hand board = boardFromCommunityFive(community_cards);
    ompeval::HandEvaluator eval;
    return showdownEquityForRunout(hands, board, eval);
}

vector<double> turnEquityFromHandEvaluator(
    const vector<Hand>& hands,
    const array<uint8_t, 5>& community_cards
) {
    bool dead[ompeval::CARD_COUNT] = {};
    for (int i = 0; i < 4; ++i) {
        dead[community_cards[i]] = true;
    }
    for (const Hand& h : hands) {
        dead[h[0]] = true;
        dead[h[1]] = true;
    }

    vector<double> sum(hands.size(), 0.0);
    int n_rivers = 0;
    ompeval::HandEvaluator eval;

    for (unsigned river = 0; river < ompeval::CARD_COUNT; ++river) {
        if (dead[river]) {
            continue;
        }
        array<uint8_t, 5> full_board = community_cards;
        full_board[4] = static_cast<uint8_t>(river);

        const ompeval::Hand board = boardFromCommunityFive(full_board);
        const vector<double> runout = showdownEquityForRunout(hands, board, eval);
        for (size_t i = 0; i < hands.size(); ++i) {
            sum[i] += runout[i];
        }
        ++n_rivers;
    }

    if (n_rivers == 0) {
        throw runtime_error("turnEquityFromHandEvaluator: no valid river cards");
    }
    const double inv = 1.0 / static_cast<double>(n_rivers);
    for (double& s : sum) {
        s *= inv;
    }
    return sum;
}

}  // namespace

PlayerEquityStore::PlayerEquityStore(
    optional<filesystem::path> flop_equity_precompute_dir,
    optional<filesystem::path> turn_equity_precompute_dir
) {
    if (flop_equity_precompute_dir) {
        flop_equity_precompute_.emplace(EquityPrecomputeF32::load(*flop_equity_precompute_dir));
    }
    if (turn_equity_precompute_dir) {
        turn_equity_precompute_.emplace(EquityPrecomputeF32::load(*turn_equity_precompute_dir));
    }
}

void PlayerEquityStore::setFirstEquityStage(Stage s) {
    first_equity_stage_ = s;
}

void PlayerEquityStore::updateCards(
    const RoundCards& round_cards,
    bool log_equity_phases
) {
    stage_to_player_equity_.clear();

    for (int p : round_cards.getAlivePlayers()) {
        if (!round_cards.isHandSet(p)) {
            throw invalid_argument(
                "PlayerEquityStore::updateCards: alive player has no hole cards set"
            );
        }
    }

    const int n_players = round_cards.getNumberOfPlayers();
    if (n_players >= 16) {
        throw invalid_argument(
            "PlayerEquityStore::updateCards: at most 15 table seats supported for equity masks"
        );
    }

    const array<uint8_t, 5>& community_cards = round_cards.getCommunityCards();
    const uint16_t mask_limit = uint16_t(1u << n_players);

    using clock = chrono::steady_clock;
    int total_equity_calls = 0;
    clock::time_point total_t0{};
    if (log_equity_phases) {
        total_t0 = clock::now();
    }

    for (Stage stage = first_equity_stage_; stage <= Stage::RIVER; stage = Stage(stage + 1)) {
        int street_equity_calls = 0;
        clock::time_point street_t0{};
        if (log_equity_phases) {
            street_t0 = clock::now();
        }

        for (uint16_t player_mask = 0; player_mask < mask_limit; ++player_mask) {
            vector<int> indices = playerMaskToIndices(player_mask);
            if (indices.size() < 2) {
                continue;
            }

            bool skip = false;
            for (int p : indices) {
                if (!round_cards.isPlayerAlive(p)) {
                    skip = true;
                    break;
                }
            }
            if (skip) {
                continue;
            }

            vector<Hand> hands;
            hands.reserve(indices.size());
            for (int p : indices) {
                hands.push_back(round_cards.getPlayerHand(p));
            }

            vector<double> equity = calculateEquity(stage, hands, community_cards);
            stage_to_player_equity_[stage][player_mask] = equity;
            ++street_equity_calls;
        }

        total_equity_calls += street_equity_calls;

        if (log_equity_phases) {
            const double street_ms = chrono::duration<double, milli>(clock::now() - street_t0).count();
            cerr << "[PlayerEquityStore] updateCards street=" << to_string(stage)
                 << " equity_computations=" << street_equity_calls
                 << " time_ms=" << street_ms << '\n';
        }
    }

    if (log_equity_phases) {
        const double total_ms = chrono::duration<double, milli>(clock::now() - total_t0).count();
        cerr << "[PlayerEquityStore] updateCards total equity_computations=" << total_equity_calls
             << " total_time_ms=" << total_ms << '\n';
    }

    stage_to_player_equity_[Stage::SHOWDOWN] = stage_to_player_equity_[Stage::RIVER];
}


const vector<double>& PlayerEquityStore::getEquity(
    Stage stage,
    vector<int> players
) const {
    const auto& equity_on_stage_by_mask = stage_to_player_equity_.at(stage);
    return equity_on_stage_by_mask.at(indicesToPlayerMask(players));
}


vector<double> PlayerEquityStore::calculateEquity(
    Stage stage,
    const vector<Hand>& hands,
    const array<uint8_t, 5>& community_cards
) const {
    if (stage == Stage::RIVER) {
        return riverEquityFromHandEvaluator(hands, community_cards);
    
    } else if (
        stage == Stage::TURN
        && hands.size() == 2
        && turn_equity_precompute_
    ) {
        return turnEquityFromPrecompute(*turn_equity_precompute_, hands, community_cards);
    
    } else if (stage == Stage::TURN) {
        return turnEquityFromHandEvaluator(hands, community_cards);
    
    } else if (
        stage == Stage::FLOP 
        && hands.size() == 2 
        && flop_equity_precompute_
    ) {
        return flopEquityFromPrecompute(
            *flop_equity_precompute_, hands, community_cards
        );
    }

    // general case: use ompeval::EquityCalculator

    ompeval::EquityCalculator calculator;
    vector<ompeval::CardRange> ranges;
    ranges.reserve(hands.size());

    for (size_t i = 0; i < hands.size(); ++i) {
        ranges.push_back(ompeval::CardRange({hands[i]}));
    }

    int n_board_cards;
    if (stage == Stage::PREFLOP) {
        n_board_cards = 0;
    } else if (stage == Stage::FLOP) {
        n_board_cards = 3;
    } else {
        throw runtime_error("Invalid stage for EquityCalculator path");
    }

    uint64_t board_mask = 0;
    for (int i = 0; i < n_board_cards; i++) {
        board_mask |= ompeval::EquityCalculator::cardIdxToBitMask(community_cards[i]);
    }

    bool enumerate_all = true;
    uint64_t dead_cards = 0;
    double update_interval = 0.2;
    double stdev_target = 5e-5;
    unsigned thread_count = 0;
    bool success = calculator.start(
        ranges, board_mask,
        dead_cards, enumerate_all,
        stdev_target, nullptr,
        update_interval, thread_count
    );
    if (!success) {
        throw runtime_error("Failed to start equity calculation");
    }
    calculator.wait();

    ompeval::EquityCalculator::Results results = calculator.getResults();

    vector<double> equity(results.equity, results.equity + hands.size());
    return equity;
}


vector<int> PlayerEquityStore::playerMaskToIndices(uint16_t player_mask) {
    vector<int> indices;
    for (int i = 0; i < 16; i++) {
        if (player_mask & (1u << i)) {
            indices.push_back(i);
        }
    }
    return indices;
}

uint16_t PlayerEquityStore::indicesToPlayerMask(const vector<int>& indices) {
    uint16_t player_mask = 0;
    for (int index : indices) {
        player_mask |= (1u << index);
    }
    return player_mask;
}

vector<double> PlayerEquityStore::flopEquityFromPrecompute(
    const EquityPrecomputeF32& pre,
    const vector<Hand>& hands,
    const array<uint8_t, 5>& community_cards
) {
    const vector<uint8_t> flop_cards{
        community_cards[0],
        community_cards[1],
        community_cards[2],
    };
    const float e0 = pre.getFirstPlayerEquity(hands[0], hands[1], flop_cards);
    const double d0 = static_cast<double>(e0);
    return {d0, 1.0 - d0};
}

vector<double> PlayerEquityStore::turnEquityFromPrecompute(
    const EquityPrecomputeF32& pre,
    const vector<Hand>& hands,
    const array<uint8_t, 5>& community_cards
) {
    const vector<uint8_t> turn_board{
        community_cards[0],
        community_cards[1],
        community_cards[2],
        community_cards[3],
    };
    const float e0 = pre.getFirstPlayerEquity(hands[0], hands[1], turn_board);
    const double d0 = static_cast<double>(e0);
    return {d0, 1.0 - d0};
}
