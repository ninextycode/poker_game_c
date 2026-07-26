#include "solver/round_cards/equity_calc.h"

#include "ompeval/EquityCalculator.h"

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#include "ompeval/HandEvaluator.h"
#include "ompeval/Hand.h"
#pragma GCC diagnostic pop

#include <algorithm>
#include <array>
#include <filesystem>
#include <iostream>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string_view>

using namespace std;

namespace {

optional<EquityPrecomputeU16> loadPrecomputeLogged(
    string_view stage_label,
    const optional<filesystem::path>& path
) {
    if (!path) {
        return nullopt;
    }
    cout << "loading " << stage_label << " equity precompute (u16) from \"" << path->filename().string() << "\""
         << endl;
    optional<EquityPrecomputeU16> loaded = EquityPrecomputeU16::load(*path);
    cout << "loaded " << stage_label << " equity precompute" << endl;
    return loaded;
}

ompeval::Hand cardsToOmpevalHand(const Hand& hand, span<const uint8_t> community_cards) {
    ompeval::Hand omp_hand(ompeval::Hand::empty());
    for (uint8_t card : hand) {
        omp_hand += ompeval::Hand(static_cast<unsigned int>(card));
    }
    for (uint8_t card : community_cards) {
        omp_hand += ompeval::Hand(static_cast<unsigned int>(card));
    }
    return omp_hand;
}

}  // namespace

void EquityCalc::initialize(
    optional<filesystem::path> preflop_equity_precompute,
    optional<filesystem::path> flop_equity_precompute,
    optional<filesystem::path> turn_equity_precompute
) {
    lock_guard<mutex> lock(singleton_mutex_);
    singleton_ = unique_ptr<EquityCalc>(new EquityCalc(
        std::move(preflop_equity_precompute),
        std::move(flop_equity_precompute),
        std::move(turn_equity_precompute)
    ));
}

void EquityCalc::initializeDataFolder(const filesystem::path& root, bool skip_turn) {
    error_code ec;
    const filesystem::path abs = filesystem::absolute(root, ec);
    if (ec) {
        throw runtime_error(
            "EquityCalc::initializeFromEquityDataRoot: could not resolve path: " + root.string()
        );
    }
    if (!filesystem::exists(abs, ec) || !filesystem::is_directory(abs, ec)) {
        throw runtime_error(
            "EquityCalc::initializeFromEquityDataRoot: not a directory: " + abs.string()
        );
    }

    static constexpr array<const char*, 3> kStageSubdirs{{
        "preflop_mph_data",
        "flop_mph_data",
        "turn_mph_data",
    }};
    array<optional<filesystem::path>, 3> stage_paths{};
    for (size_t i = 0; i < kStageSubdirs.size(); ++i) {
        error_code e2;
        const filesystem::path d = abs / kStageSubdirs[i];
        if (filesystem::is_directory(d, e2)
            && filesystem::is_regular_file(d / "mph.bin", e2)
            && filesystem::is_regular_file(d / "flat_equity_u16.bin", e2)) {
            stage_paths[i] = d;
        } else {
            stage_paths[i] = nullopt;
        }
    }
    if (skip_turn) {
        stage_paths[2] = nullopt;
        cout << "EquityCalc: skipping turn_mph_data (skip_turn=true)\n";
    }

    cout << "Loading precomputed equity from " << abs.generic_string() << endl;
    initialize(stage_paths[0], stage_paths[1], skip_turn ? nullopt : stage_paths[2]);
}

const EquityCalc& EquityCalc::instance() {
    lock_guard<mutex> lock(singleton_mutex_);
    if (!singleton_) {
        throw runtime_error("EquityCalc: not initialized");
    }
    return *singleton_;
}

const shared_ptr<EquityCalc>& EquityCalc::instance_ptr() {
    lock_guard<mutex> lock(singleton_mutex_);
    if (!singleton_) {
        throw runtime_error("EquityCalc: not initialized");
    }
    return singleton_;
}


vector<double> EquityCalc::getEquityPreTurn(
    span<const Hand> hands,
    span<const uint8_t> community_cards
) const {
    if (hands.size() == 2) {
        vector<double> output(hands.size());
        output[0] = getEquityPreTurnFirstPlayer(hands[0], hands[1], community_cards);
        output[1] = 1.0 - output[0];
        return output;
    }

    vector<ompeval::CardRange> ranges;
    for (const Hand& hand : hands) {
        const vector<array<uint8_t, 2>> combos{hand.toArray()};
        ranges.emplace_back(combos);
    }
    
    uint64_t board_mask = 0;
    for (uint8_t card : community_cards) { 
        board_mask |= ompeval::EquityCalculator::cardIdxToBitMask(card);
    }

    bool enumerate_all = true;
    uint64_t dead_cards = 0;
    double update_interval = 0.2;
    double std_ev_target = 5e-5;
    unsigned thread_count = 0;

    bool success = equity_calc_.start(
        ranges,
        board_mask,
        dead_cards,
        enumerate_all,
        std_ev_target,
        nullptr,
        update_interval,
        thread_count
    );

    if (!success) {
        throw runtime_error("getEquityPreTurn: failed to start equity calculation");
    }
    equity_calc_.wait();

    auto results = equity_calc_.getResults();

    double* eq_start = results.equity;
    double* eq_end = results.equity + hands.size();

    return vector<double>(eq_start, eq_end);
}

vector<double> EquityCalc::getEquityTurn(
    span<const Hand> hands,
    span<const uint8_t> community_cards
) const {
    array<bool, 52> used{};

    for (const Hand& hand : hands) {
        for (uint8_t card : hand) { used[card] = true; }
    }

    for (uint8_t card : community_cards) { used[card] = true; }
    
    vector<double> sum_equity(hands.size(), 0.0);

    double n_turns = 0.0;
    array<uint8_t, 5> river_board{};
    copy(community_cards.begin(), community_cards.begin() + 4, river_board.begin());

    for (uint8_t card = 0; card < 52; ++card) {
        if (used[card]) { continue; }
    
        n_turns += 1.0;

        river_board[4] = card;

        vector<uint16_t> ranks;
        uint16_t best = 0;
        double n_best = 0;

        for (const Hand& hand : hands) {
            ompeval::Hand omp_hand = cardsToOmpevalHand(
                hand, span<const uint8_t>(river_board.data(), 5)
            );
            uint16_t rank = hand_eval_.evaluate(omp_hand);
            
            ranks.push_back(rank);
            
            if (rank > best) {
                best = rank;
                n_best = 1.0; 
            } else if (rank == best) {
                n_best += 1.0;
            }
        }
 
        for (size_t i = 0; i < hands.size(); ++i) {
            if (ranks[i] == best) {
                sum_equity[i] += 1.0 / n_best;
            }
        }
    }

    for (size_t i = 0; i < hands.size(); ++i) {
        sum_equity[i] /= n_turns;
    }

    return sum_equity;
}


vector<double> EquityCalc::getEquityRiver(
    span<const Hand> hands,
    span<const uint8_t> community_cards
) const {
    vector<uint16_t> ranks;
    uint16_t best = 0;
    double n_best = 0;
    for (const Hand& hand : hands) {
        ompeval::Hand omp_hand = cardsToOmpevalHand(hand, community_cards);
        uint16_t rank = hand_eval_.evaluate(omp_hand);
        ranks.push_back(rank);
        if (rank > best) {
            best = rank;
            n_best = 1.0;
        } else if (rank == best) {
            n_best += 1.0;
        }
    }

    vector<double> equity(hands.size(), 0.0);
    for (size_t i = 0; i < hands.size(); ++i) {
        if (ranks[i] == best) {
            equity[i] += 1.0 / n_best;
        }
    }

    return equity;
}


EquityCalc::EquityCalc(
    optional<filesystem::path> preflop_equity_precompute,
    optional<filesystem::path> flop_equity_precompute,
    optional<filesystem::path> turn_equity_precompute
) :
    preflop_precomp_(loadPrecomputeLogged("preflop", preflop_equity_precompute)),
    flop_precomp_(loadPrecomputeLogged("flop", flop_equity_precompute)),
    turn_precomp_(loadPrecomputeLogged("turn", turn_equity_precompute))
{}


void EquityCalc::getEquityInto(
    span<const Hand> hands,
    span<const uint8_t> community_cards,
    span<double> output,
    bool is_canonical
) const {
    if (output.size() < hands.size()) {
        throw invalid_argument("getEquityInto: output span is too small");
    }

    if (hands.size() == 2) {
        double first_player_equity =
            getEquityFirstPlayer(
                hands[0], hands[1], community_cards, is_canonical
            );
        output[0] = first_player_equity;
        output[1] = 1.0 - first_player_equity;
        return;
    }

    // TODO remove
    vector<double> equity = [&]() {
        switch (community_cards.size()) {
            case 0:
            case 3:
                return getEquityPreTurn(hands, community_cards);
            case 4:
                return getEquityTurn(hands, community_cards);
            case 5:
                return getEquityRiver(hands, community_cards);
            default:
                throw invalid_argument("getEquityInto: community_cards.size must be 0, 3, 4, or 5");
        }
    }();

    for (size_t i = 0; i < hands.size(); ++i) {
        output[i] = equity[i];
    }
}


vector<double> EquityCalc::getEquity(
    span<const Hand> hands,
    span<const uint8_t> community_cards
) const {
    vector<double> output(hands.size());
    getEquityInto(hands, community_cards, output, false);
    return output;
}


double EquityCalc::getEquity(
    span<const Hand> hands,
    span<const uint8_t> community_cards,
    size_t player_index,
    bool is_canonical
) const {
    if (player_index >= hands.size()) {
        throw invalid_argument("getEquity: player_index out of range");
    }

    if (hands.size() == 2) {
        double first_player_equity = getEquityFirstPlayer(
            hands[0], hands[1], community_cards, is_canonical
        );
        return player_index == 0 ? first_player_equity : 1.0 - first_player_equity;
    }

    vector<double> output(hands.size());
    getEquityInto(hands, community_cards, output, is_canonical);
    return output[player_index];
}


double EquityCalc::getEquityFirstPlayer(
    const Hand& hand_1, const Hand& hand_2,
    span<const uint8_t> community_cards,
    bool is_canonical
) const {
    switch (community_cards.size()) {
        case 0:
            return getEquityPreflopFirstPlayer(hand_1, hand_2, is_canonical);
        case 3:
            return getEquityFlopFirstPlayer(hand_1, hand_2, community_cards, is_canonical);
        case 4:
            return getEquityTurnFirstPlayer(hand_1, hand_2, community_cards, is_canonical);
        case 5:
            return getEquityRiverFirstPlayer(hand_1, hand_2, community_cards);
        default:
            throw invalid_argument("getEquity: community_cards.size must be 0, 3, 4, or 5");
    }
}


double EquityCalc::getEquityPreflopFirstPlayer(
    const Hand& hand_1, const Hand& hand_2, bool is_canonical
) const {
    if (preflop_precomp_.has_value()) {
        return preflop_precomp_->getFirstPlayerEquity(
            hand_1, hand_2, span<const uint8_t>{}, is_canonical
        );
    } else {
        return getEquityPreTurnFirstPlayer(hand_1, hand_2, {});
    }
}


double EquityCalc::getEquityPreTurnFirstPlayer(
    const Hand& hand_1,
    const Hand& hand_2,
    span<const uint8_t> community_cards
) const {
    const vector<array<uint8_t, 2>> combos_1{hand_1.toArray()};
    const vector<array<uint8_t, 2>> combos_2{hand_2.toArray()};
    vector<ompeval::CardRange> ranges;
    ranges.emplace_back(combos_1);
    ranges.emplace_back(combos_2);

    uint64_t board_mask = 0;
    for (uint8_t card : community_cards) {
        board_mask |= ompeval::EquityCalculator::cardIdxToBitMask(card);
    }

    bool enumerate_all = true;
    uint64_t dead_cards = 0;
    double update_interval = 0.2;
    double std_ev_target = 5e-5;
    unsigned thread_count = 0;

    bool success = equity_calc_.start(
        ranges,
        board_mask,
        dead_cards,
        enumerate_all,
        std_ev_target,
        nullptr,
        update_interval,
        thread_count
    );

    if (!success) {
        throw runtime_error("getEquityPreTurnFirstPlayer: failed to start equity calculation");
    }
    equity_calc_.wait();

    return equity_calc_.getResults().equity[0];
}


double EquityCalc::getEquityFlopFirstPlayer(
    const Hand& hand_1,
    const Hand& hand_2,
    span<const uint8_t> community_cards,
    bool is_canonical
) const {
    if (flop_precomp_.has_value()) {
        return flop_precomp_->getFirstPlayerEquity(
            hand_1, hand_2, community_cards, is_canonical
        );
    } else {
        return getEquityPreTurnFirstPlayer(
            hand_1, hand_2, community_cards
        );
    }
}

double EquityCalc::getEquityTurnFirstPlayer(
    const Hand& hand_1,
    const Hand& hand_2,
    span<const uint8_t> community_cards,
    bool is_canonical
) const {
    if (turn_precomp_.has_value()) {
        return turn_precomp_->getFirstPlayerEquity(
            hand_1, hand_2, community_cards, is_canonical
        );
    } else {
        return getEquityTurnFirstPlayerFallback(
            hand_1, hand_2, community_cards
        );
    }
}


double EquityCalc::getEquityTurnFirstPlayerFallback(
    const Hand& hand_1,
    const Hand& hand_2,
    span<const uint8_t> community_cards
) const {
    array<bool, 52> used{};

    for (uint8_t card : hand_1) { used[card] = true; }
    for (uint8_t card : hand_2) { used[card] = true; }
    for (uint8_t card : community_cards) { used[card] = true; }

    double sum_equity = 0.0;
    double n_turns = 0.0;
    array<uint8_t, 5> river_board{};
    copy(community_cards.begin(), community_cards.begin() + 4, river_board.begin());

    for (uint8_t card = 0; card < 52; ++card) {
        if (used[card]) { continue; }

        n_turns += 1.0;
        river_board[4] = card;

        ompeval::Hand omp_hand_1 = cardsToOmpevalHand(
            hand_1, span<const uint8_t>(river_board.data(), 5)
        );
        ompeval::Hand omp_hand_2 = cardsToOmpevalHand(
            hand_2, span<const uint8_t>(river_board.data(), 5)
        );
        uint16_t rank_1 = hand_eval_.evaluate(omp_hand_1);
        uint16_t rank_2 = hand_eval_.evaluate(omp_hand_2);

        if (rank_1 > rank_2) {
            sum_equity += 1.0;
        } else if (rank_1 == rank_2) {
            sum_equity += 0.5;
        }
    }

    return sum_equity / n_turns;
}


double EquityCalc::getEquityRiverFirstPlayer(
    const Hand& hand_1,
    const Hand& hand_2,
    span<const uint8_t> community_cards
) const {
    ompeval::Hand omp_hand_1 = cardsToOmpevalHand(hand_1, community_cards);
    ompeval::Hand omp_hand_2 = cardsToOmpevalHand(hand_2, community_cards);
    
    uint16_t rank_1 = hand_eval_.evaluate(omp_hand_1);
    uint16_t rank_2 = hand_eval_.evaluate(omp_hand_2);

    if (rank_1 > rank_2) {
        return 1.0;
    } else if (rank_1 < rank_2) {
        return 0.0;
    } else { // equal ranks
        return 0.5;
    }
}
