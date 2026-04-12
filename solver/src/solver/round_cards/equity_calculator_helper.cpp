#include "solver/round_cards/equity_calculator_helper.h"

#include "round_view/canonical_form_cards.h"

#include "ompeval/EquityCalculator.h"

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#include "ompeval/HandEvaluator.h"
#include "ompeval/Hand.h"
#pragma GCC diagnostic pop

#include <iostream>
#include <optional>
#include <stdexcept>

namespace {

template <std::size_t NBoard>
std::optional<std::array<std::uint8_t, 4 + NBoard>> huCanonicalPackedCards(
    const std::vector<Hand>& hands,
    const std::array<std::uint8_t, 5>& community_cards
) {
    if (hands.size() != 2) {
        return std::nullopt;
    }
    std::vector<std::uint8_t> board;
    board.reserve(NBoard);
    for (std::size_t i = 0; i < NBoard; ++i) {
        board.push_back(community_cards[i]);
    }
    const auto canon = CanonicalFormCards::handsAndBoardToCanonical(hands, board);
    if (!CanonicalFormCards::isCanonicalHandsAndBoard(canon, hands, board)) {
        return std::nullopt;
    }
    std::array<std::uint8_t, 4 + NBoard> out{};
    out[0] = canon.hands[0].hand[0];
    out[1] = canon.hands[0].hand[1];
    out[2] = canon.hands[1].hand[0];
    out[3] = canon.hands[1].hand[1];
    for (std::size_t i = 0; i < NBoard; ++i) {
        out[4 + i] = canon.community_cards[i];
    }
    return out;
}

ompeval::Hand boardFromCommunityFive(const std::array<std::uint8_t, 5>& community_cards) {
    ompeval::Hand board(ompeval::Hand::empty());
    for (int i = 0; i < 5; ++i) {
        board += ompeval::Hand(static_cast<unsigned>(community_cards[i]));
    }
    return board;
}

}  // namespace

EquityCalculatorHelper::EquityCalculatorHelper() : EquityCalculatorHelper(Config{}) {}

EquityCalculatorHelper::EquityCalculatorHelper(Config cfg)
    : cfg_(std::move(cfg)) {
    if (cfg_.flop_equity_precompute_dir && !cfg_.flop_equity_precompute_dir->empty()) {
        try {
            flop_precomp_.emplace(EquityPrecomputeF32::load(*cfg_.flop_equity_precompute_dir));
        } catch (const std::exception& ex) {
            std::cerr << "EquityCalculatorHelper: could not load flop precompute from "
                      << cfg_.flop_equity_precompute_dir->string() << " (" << ex.what() << ")\n";
        }
    }
    if (cfg_.turn_equity_precompute_dir && !cfg_.turn_equity_precompute_dir->empty()) {
        try {
            turn_precomp_.emplace(EquityPrecomputeF32::load(*cfg_.turn_equity_precompute_dir));
        } catch (const std::exception& ex) {
            std::cerr << "EquityCalculatorHelper: could not load turn precompute from "
                      << cfg_.turn_equity_precompute_dir->string() << " (" << ex.what() << ")\n";
        }
    }
}

std::vector<double> EquityCalculatorHelper::riverEquityFromHandEvaluator(
    const std::vector<Hand>& hands,
    const std::array<std::uint8_t, 5>& community_cards
) {
    const ompeval::Hand board = boardFromCommunityFive(community_cards);
    ompeval::HandEvaluator eval;
    std::vector<std::uint16_t> ranks;
    ranks.reserve(hands.size());
    for (const Hand& h : hands) {
        ompeval::Hand full = board
            + ompeval::Hand(static_cast<unsigned>(h[0]))
            + ompeval::Hand(static_cast<unsigned>(h[1]));
        ranks.push_back(eval.evaluate(full));
    }
    const std::uint16_t best = *std::max_element(ranks.begin(), ranks.end());
    int n_win = 0;
    for (std::uint16_t r : ranks) {
        if (r == best) {
            ++n_win;
        }
    }
    const double share = 1.0 / static_cast<double>(n_win);
    std::vector<double> equity(hands.size());
    for (std::size_t i = 0; i < hands.size(); ++i) {
        equity[i] = (ranks[i] == best) ? share : 0.0;
    }
    return equity;
}

std::vector<double> EquityCalculatorHelper::runOmpevalEquity(
    Stage stage,
    const std::vector<Hand>& hands,
    const std::array<std::uint8_t, 5>& community_cards
) const {
    ompeval::EquityCalculator calculator;
    std::vector<ompeval::CardRange> ranges;
    ranges.reserve(hands.size());

    for (const Hand& hand : hands) {
        ranges.push_back(ompeval::CardRange({hand}));
    }

    int n_board_cards;
    if (stage == Stage::PREFLOP) {
        n_board_cards = 0;
    } else if (stage == Stage::FLOP) {
        n_board_cards = 3;
    } else if (stage == Stage::TURN) {
        n_board_cards = 4;
    } else {
        throw std::runtime_error("EquityCalculatorHelper::runOmpevalEquity: invalid stage");
    }

    std::uint64_t board_mask = 0;
    for (int i = 0; i < n_board_cards; i++) {
        board_mask |= ompeval::EquityCalculator::cardIdxToBitMask(community_cards[i]);
    }

    constexpr bool enumerate_all = true;
    constexpr std::uint64_t dead_cards = 0;
    constexpr double update_interval = 0.2;
    constexpr double stdev_target = 5e-5;
    constexpr unsigned thread_count = 1;
    const bool success = calculator.start(
        ranges,
        board_mask,
        dead_cards,
        enumerate_all,
        stdev_target,
        nullptr,
        update_interval,
        thread_count
    );
    if (!success) {
        throw std::runtime_error("EquityCalculatorHelper: Failed to start equity calculation");
    }
    calculator.wait();

    const ompeval::EquityCalculator::Results results = calculator.getResults();
    return std::vector<double>(results.equity, results.equity + hands.size());
}

std::vector<double> EquityCalculatorHelper::calculateEquity(
    Stage stage,
    const std::vector<Hand>& hands,
    const std::array<std::uint8_t, 5>& community_cards
) const {
    if (hands.empty()) {
        throw std::invalid_argument("EquityCalculatorHelper::calculateEquity: empty hands");
    }

    if (stage == Stage::RIVER || stage == Stage::SHOWDOWN) {
        return riverEquityFromHandEvaluator(hands, community_cards);
    }

    if (hands.size() == 2 && flop_precomp_ && stage == Stage::FLOP) {
        const std::vector<std::uint8_t> b = {
            community_cards[0],
            community_cards[1],
            community_cards[2]
        };
        const float v = flop_precomp_->getFirstPlayerEquity(hands[0], hands[1], b);
        const double d = static_cast<double>(v);
        return {d, 1.0 - d};
    }

    if (hands.size() == 2 && turn_precomp_ && stage == Stage::TURN) {
        const std::vector<std::uint8_t> b = {
            community_cards[0],
            community_cards[1],
            community_cards[2],
            community_cards[3]
        };
        const float v = turn_precomp_->getFirstPlayerEquity(hands[0], hands[1], b);
        const double d = static_cast<double>(v);
        return {d, 1.0 - d};
    }

    if (!cfg_.enable_ompeval_equity_cache || hands.size() != 2) {
        return runOmpevalEquity(stage, hands, community_cards);
    }

    if (stage == Stage::PREFLOP) {
        const auto pack = huCanonicalPackedCards<0>(hands, community_cards);
        if (!pack) {
            return runOmpevalEquity(stage, hands, community_cards);
        }
        {
            std::lock_guard<std::mutex> lock(preflop_cache_mu_);
            const auto it = preflop_equity_cache_.find(*pack);
            if (it != preflop_equity_cache_.end()) {
                return it->second;
            }
        }
        std::vector<double> out = runOmpevalEquity(stage, hands, community_cards);
        std::lock_guard<std::mutex> lock(preflop_cache_mu_);
        preflop_equity_cache_.insert({*pack, out});
        return out;
    }

    if (stage == Stage::FLOP) {
        const auto pack = huCanonicalPackedCards<3>(hands, community_cards);
        if (!pack) {
            return runOmpevalEquity(stage, hands, community_cards);
        }
        {
            std::lock_guard<std::mutex> lock(flop_cache_mu_);
            const auto it = flop_equity_cache_.find(*pack);
            if (it != flop_equity_cache_.end()) {
                return it->second;
            }
        }
        std::vector<double> out = runOmpevalEquity(stage, hands, community_cards);
        std::lock_guard<std::mutex> lock(flop_cache_mu_);
        flop_equity_cache_.insert({*pack, out});
        return out;
    }

    if (stage == Stage::TURN) {
        const auto pack = huCanonicalPackedCards<4>(hands, community_cards);
        if (!pack) {
            return runOmpevalEquity(stage, hands, community_cards);
        }
        {
            std::lock_guard<std::mutex> lock(turn_cache_mu_);
            const auto it = turn_equity_cache_.find(*pack);
            if (it != turn_equity_cache_.end()) {
                return it->second;
            }
        }
        std::vector<double> out = runOmpevalEquity(stage, hands, community_cards);
        std::lock_guard<std::mutex> lock(turn_cache_mu_);
        turn_equity_cache_.insert({*pack, out});
        return out;
    }

    throw std::runtime_error("EquityCalculatorHelper::calculateEquity: invalid stage");
}
