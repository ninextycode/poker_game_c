#include "solver/round_cards/equity_cache.h"
#include "hand_data/card.h"
#include "round_view/canonical_form_cards.h"
#include "solver/misc_utils/log_utils.h"
#include "solver/round_cards/cube_indexing.h"
#include "solver/round_cards/equity_calc.h"
#include "solver/round_cards/generate_combinations.h"
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <utility>
#include <omp.h>


namespace {

constexpr float k_equity_conflict_tol = 1e-5f;
constexpr const char* k_log_prefix = "[FirstPlayerEquityCache]";

using Clock = chrono::steady_clock;

double elapsedSec(Clock::time_point t0) {
    return chrono::duration<double>(Clock::now() - t0).count();
}

void logPrecomputeStep(const string& label, double sec) {
    cerr << k_log_prefix << ' ' << label << ": "
         << log_utils::formatDouble(sec, 4) << " s\n";
}

void logPrecomputeStep(
    const string& label, double sec, const string& detail
) {
    cerr << k_log_prefix << ' ' << label << ": "
         << log_utils::formatDouble(sec, 4) << " s (" << detail << ")\n";
}

bool sortHands(Hand& hand0, Hand& hand1) {
    hand0 = hand0.sorted();
    hand1 = hand1.sorted();
    if (hand0 > hand1) {
        swap(hand0, hand1);
        return true;
    }
    return false;
}

string formatCards(const vector<uint8_t>& cards) {
    string s;
    for (size_t i = 0; i < cards.size(); ++i) {
        if (i > 0) {
            s += ' ';
        }
        s += Card::cardIndexToString(cards[i]);
    }
    return s.empty() ? "-" : s;
}

string formatEquityConflict(
    Stage stage,
    uint64_t intermediate_key,
    float existing_equity,
    float new_equity
) {
    // Key packs hand0[0], hand0[1], hand1[0], hand1[1], then community cards.
    const size_t n_cards = 4 + nCardsOnStage(stage);
    const vector<uint8_t> cards =
        CanonicalFormCards::getCardsById(intermediate_key, n_cards);
    const vector<uint8_t> hand0_cards(cards.begin(), cards.begin() + 2);
    const vector<uint8_t> hand1_cards(cards.begin() + 2, cards.begin() + 4);
    const vector<uint8_t> community_cards(cards.begin() + 4, cards.end());

    ostringstream oss;
    oss << "FirstPlayerEquityCache: conflicting equity\n"
        << "  stage=" << to_string(stage) << "\n"
        << "  intermediate_key=" << intermediate_key << "\n"
        << "  hands: " << formatCards(hand0_cards) << " vs " << formatCards(hand1_cards) << "\n"
        << "  board=[" << formatCards(community_cards) << "]\n"
        << "  existing equity=" << existing_equity << "\n"
        << "  new equity=" << new_equity << "\n"
        << "  diff=" << fabs(existing_equity - new_equity)
        << " (tolerance=" << k_equity_conflict_tol << ")";
    return oss.str();
}

}  // namespace


const FirstPlayerEquityCache::EquityMap&
FirstPlayerEquityCache::getEquityMap(Stage stage) const {
    switch (stage) {
        case Stage::PREFLOP: return preflop_equity_cache_;
        case Stage::FLOP: return flop_equity_cache_;
        case Stage::TURN: return turn_equity_cache_;
        default:
            throw invalid_argument("FirstPlayerEquityCache: invalid stage");
    }
}

FirstPlayerEquityCache::EquityMap&
FirstPlayerEquityCache::getEquityMap(Stage stage) {
    switch (stage) {
        case Stage::PREFLOP: return preflop_equity_cache_;
        case Stage::FLOP: return flop_equity_cache_;
        case Stage::TURN: return turn_equity_cache_;
        default:
            throw invalid_argument("FirstPlayerEquityCache: invalid stage");
    }
}


void FirstPlayerEquityCache::insertEquityValueInto(
    EquityMap& equity_map, Stage stage, uint64_t intermediate_key, float equity
) {
    auto [existing_it, inserted] = equity_map.try_emplace(intermediate_key, equity);
    if (!inserted && fabs(existing_it->second - equity) > k_equity_conflict_tol) {
        throw runtime_error(formatEquityConflict(
            stage,
            intermediate_key,
            existing_it->second,
            equity
        ));
    }
}


pair<uint64_t, float> FirstPlayerEquityCache::computeEquityEntry(
    const Hand& hand0,
    const Hand& hand1,
    const array<uint8_t, 5>& community_cards,
    size_t n_community
) const {
    IntermediateKey interm_key = getIntermediateKey(
        hand0, hand1, community_cards, n_community
    );
    const Hand hu_hands[2] = {hand0, hand1};
    float equity = equity_calc_.getEquity(
        hu_hands,
        span(community_cards.data(), n_community),
        0
    );
    // The key is canonical (smaller hand first); store equity in that same
    // orientation so it matches getFirstPlayerEquity's swap handling on lookup.
    if (interm_key.hands_swapped) {
        equity = 1.f - equity;
    }
    return {interm_key.key, equity};
}


void FirstPlayerEquityCache::precomputeStageBoards(
    Stage stage,
    span<const BoardPrefix> boards,
    const vector<vector<Hand>>& player_hands,
    const array<bool, 1326>& in_both_ranges
) {
    struct PrecomputeWorkItem {
        Hand hand0;
        Hand hand1;
        array<uint8_t, 5> board{};
        uint8_t n_board = 0;
    };

    const Clock::time_point stage_t0 = Clock::now();
    const string stage_label = to_string(stage);

    // Enumerate all joint deals upfront so each gets a stable index; this is cheap
    // relative to the equity computation and lets us parallelize with lock-free index
    // assignment instead of push_back.
    vector<PrecomputeWorkItem> work;
    size_t n_iterator_pairs = 0;
    size_t n_skipped_swapped = 0;
    for (size_t bi = 0; bi < boards.size(); bi++) {
        const BoardPrefix& board = boards[bi];
        const uint8_t n_board = board.n;
        span<const uint8_t> board_span(board.cards.data(), n_board);
        for (
            JointIndexIterator it(player_hands, board_span);
            it.hasValue();
            it.advance()
        ) {
            ++n_iterator_pairs;
            const vector<Hand> hands = it.getHands();
            const Hand& hand0 = hands[0];
            const Hand& hand1 = hands[1];

            // The intermediate key is orientation-independent (it sorts the two hands),
            // so the matchup (hand0, hand1) and its mirror (hand1, hand0) map to the
            // same key and the same canonical equity. The deck-sorted hands the iterator
            // yields make "hand0 > hand1" exactly the swapped orientation. We may drop
            // that swapped orientation only when the mirror is also enumerated, i.e. when
            // both hands live in *both* ranges (otherwise an asymmetric range could make
            // this the only orientation that ever appears, and skipping it would lose the
            // key entirely). Keeping the non-swapped orientation writes the identical
            // entry, halving equity work on the symmetric part of the ranges.
            if (hand0 > hand1
                && in_both_ranges[hand0.to1326Index()]
                && in_both_ranges[hand1.to1326Index()]) {
                ++n_skipped_swapped;
                continue;
            }

            PrecomputeWorkItem item;
            item.hand0 = hand0;
            item.hand1 = hand1;
            item.n_board = n_board;
            for (uint8_t j = 0; j < n_board; j++) {
                item.board[j] = board.cards[j];
            }
            work.push_back(item);
        }
    }
    const size_t n_work = work.size();
    {
        ostringstream detail;
        detail << "boards=" << boards.size()
               << ", iterator_pairs=" << n_iterator_pairs
               << ", work=" << n_work
               << ", skipped_swapped=" << n_skipped_swapped;
        if (n_iterator_pairs > 0) {
            detail << ", skipped_pct="
                   << log_utils::formatDouble(
                          100.0 * static_cast<double>(n_skipped_swapped)
                              / static_cast<double>(n_iterator_pairs),
                          1
                      ) << '%';
        }
        logPrecomputeStep(stage_label + " enumerate", elapsedSec(stage_t0), detail.str());
    }

    vector<uint64_t> keys(n_work);
    vector<float> equities(n_work);

    const Clock::time_point compute_t0 = Clock::now();
    #pragma omp parallel for schedule(dynamic, 64)
    for (size_t i = 0; i < n_work; i++) {
        auto [key, equity] = computeEquityEntry(
            work[i].hand0,
            work[i].hand1,
            work[i].board,
            work[i].n_board
        );
        keys[i] = key;
        equities[i] = equity;
    }
    logPrecomputeStep(
        stage_label + " compute",
        elapsedSec(compute_t0),
        "entries=" + to_string(n_work)
    );

    const Clock::time_point map_t0 = Clock::now();
    EquityMap& dst = getEquityMap(stage);
    dst.reserve(dst.size() + n_work);
    for (size_t i = 0; i < n_work; i++) {
        insertEquityValueInto(dst, stage, keys[i], equities[i]);
    }
    logPrecomputeStep(
        stage_label + " map_build",
        elapsedSec(map_t0),
        "map_size=" + to_string(dst.size())
    );

    logPrecomputeStep(stage_label + " total", elapsedSec(stage_t0));
}


void FirstPlayerEquityCache::precompute(
    const HandRange& first_player_range,
    const HandRange& second_player_range,
    span<const uint8_t> fixed_community_cards,
    Stage first_stage,
    Stage last_stage
) {
    if (first_stage < Stage::PREFLOP || first_stage > Stage::TURN
        || last_stage < Stage::PREFLOP || last_stage > Stage::TURN
        || first_stage > last_stage) {
        throw invalid_argument(
            "FirstPlayerEquityCache::precompute: invalid stage range"
        );
    }

    size_t n_fixed_cc = fixed_community_cards.size();
    if (n_fixed_cc != 0 &&
        n_fixed_cc != 3 &&
        n_fixed_cc != 4 &&
        n_fixed_cc != 5
    ) {
        throw invalid_argument("FirstPlayerEquityCache: wrong fixed_community_cards size");
    }

    if (n_fixed_cc == 5) {
        // precompute: fixed river board, no cacheable stages
        return;
    }

    const Clock::time_point precompute_t0 = Clock::now();
    cout << k_log_prefix << " precompute start (stages "
         << to_string(first_stage) << ".." << to_string(last_stage) << ")\n";

    array<uint8_t, 5> fixed_community_buf{};
    copy(fixed_community_cards.begin(), fixed_community_cards.end(), fixed_community_buf.begin());
    if (n_fixed_cc > 3) {
        sort(fixed_community_buf.begin(), fixed_community_buf.begin() + 3);
    }
    span<const uint8_t> fixed_community_cards_span(
        fixed_community_buf.data(), n_fixed_cc
    );

    const Clock::time_point setup_t0 = Clock::now();
    const vector<vector<Hand>> player_hands = {
        first_player_range.getAliveHands(fixed_community_cards_span),
        second_player_range.getAliveHands(fixed_community_cards_span),
    };

    // Hands present in BOTH players' ranges. Used to drop the redundant swapped
    // orientation of a matchup without losing keys that only one range can produce.
    const array<bool, 1326> in_first =
        first_player_range.getAliveHandsMask(fixed_community_cards_span);
    const array<bool, 1326> in_second =
        second_player_range.getAliveHandsMask(fixed_community_cards_span);
    array<bool, 1326> in_both_ranges{};
    size_t n_in_both = 0;
    for (size_t i = 0; i < in_both_ranges.size(); i++) {
        in_both_ranges[i] = in_first[i] && in_second[i];
        if (in_both_ranges[i]) {
            ++n_in_both;
        }
    }
    {
        ostringstream detail;
        detail << "p0_hands=" << player_hands[0].size()
               << ", p1_hands=" << player_hands[1].size()
               << ", in_both=" << n_in_both;
        logPrecomputeStep("setup", elapsedSec(setup_t0), detail.str());
    }

    auto should_compute_stage = [&](Stage stage) {
        return first_stage <= stage && stage <= last_stage;
    };

    // hands only (preflop) — a single empty board
    if (should_compute_stage(Stage::PREFLOP)) {
        BoardPrefix empty_board{};
        precomputeStageBoards(
            Stage::PREFLOP,
            span<const BoardPrefix>(&empty_board, 1),
            player_hands,
            in_both_ranges
        );
    }

    // hands + fixed community cards, by stages, starting with 3 for flop
    for (
        size_t n_fixed_cards = 3;
        n_fixed_cards <= n_fixed_cc;
        n_fixed_cards++
    ) {
        Stage stage = stageFromNCommunityCards(n_fixed_cards);
        if (!should_compute_stage(stage)) { continue; }

        BoardPrefix prefix{};
        prefix.n = static_cast<uint8_t>(n_fixed_cards);
        for (size_t i = 0; i < n_fixed_cards; i++) {
            prefix.cards[i] = fixed_community_cards_span[i];
        }
        precomputeStageBoards(stage, span<const BoardPrefix>(&prefix, 1), player_hands, in_both_ranges);
    }

    // generate combinations of extra community cards, till turn
    // do not compute river, call equity_calc directly
    vector<bool> fixed_community_cards_mask(52, false);
    for (uint8_t card : fixed_community_cards_span) {
        fixed_community_cards_mask[card] = true;
    }

    size_t max_extra_cards = 4 - n_fixed_cc;
    size_t n_extra_cards;
    if (n_fixed_cc == 0) {
        n_extra_cards = 3;
    } else {
        n_extra_cards = 1;
    }
    for (; n_extra_cards <= max_extra_cards; n_extra_cards++) {
        Stage stage = stageFromNCommunityCards(n_fixed_cc + n_extra_cards);
        if (!should_compute_stage(stage)) { continue; }

        const Clock::time_point board_gen_t0 = Clock::now();
        vector<vector<uint8_t>> extra_cc_combs;
        generateCombinations(
            extra_cc_combs,
            n_extra_cards,
            fixed_community_cards_mask
        );

        // Expand each extra-card combination into a full board (fixed prefix + extras).
        vector<BoardPrefix> boards;
        boards.reserve(extra_cc_combs.size());
        for (const vector<uint8_t>& extra_cc : extra_cc_combs) {
            BoardPrefix prefix{};
            prefix.n = static_cast<uint8_t>(n_fixed_cc + n_extra_cards);
            for (size_t i = 0; i < n_fixed_cc; i++) {
                prefix.cards[i] = fixed_community_cards_span[i];
            }
            for (size_t i = 0; i < n_extra_cards; i++) {
                prefix.cards[i + n_fixed_cc] = extra_cc[i];
            }
            boards.push_back(prefix);
        }
        logPrecomputeStep(
            to_string(stage) + " board_gen",
            elapsedSec(board_gen_t0),
            "boards=" + to_string(boards.size())
        );

        precomputeStageBoards(stage, boards, player_hands, in_both_ranges);
    }

    logPrecomputeStep("precompute total", elapsedSec(precompute_t0));
}


float FirstPlayerEquityCache::getFirstPlayerEquity(
    const Hand& hand0,
    const Hand& hand1,
    span<const uint8_t> community_cards
) const {
    Stage stage = stageFromNCommunityCards(community_cards.size());
    if (stage == Stage::RIVER) {
        const Hand hu_hands[2] = {hand0, hand1};
        return equity_calc_.getEquity(
            hu_hands,
            community_cards,
            0
        );
    }

    IntermediateKey interm_key = getIntermediateKey(hand0, hand1, community_cards);
    float equity = getEquityMap(stage).at(interm_key.key);
    if (interm_key.hands_swapped) {
        return 1.f - equity;
    } else {
        return equity;
    }
}


FirstPlayerEquityCache::IntermediateKey FirstPlayerEquityCache::getIntermediateKey(
    Hand hand0, Hand hand1,
    span<const uint8_t> community_cards
) {
    array<uint8_t, 5> board{};
    const size_t n = community_cards.size();
    for (size_t i = 0; i < n; i++) {
        board[i] = community_cards[i];
    }
    return getIntermediateKey(hand0, hand1, board, n);
}

FirstPlayerEquityCache::IntermediateKey FirstPlayerEquityCache::getIntermediateKey(
    Hand hand0, Hand hand1,
    const array<uint8_t, 5>& community_cards,
    size_t n_community
) {
    bool swapped = sortHands(hand0, hand1);

    uint64_t key = hand0[0];
    key = key * 52 + hand0[1];
    key = key * 52 + hand1[0];
    key = key * 52 + hand1[1];

    array<uint8_t, 5> board{};
    for (size_t i = 0; i < n_community; i++) {
        board[i] = community_cards[i];
    }
    CanonicalFormCards::sortCardsInPlace(board.data(), n_community);
    for (size_t i = 0; i < n_community; i++) {
        key = key * 52 + board[i];
    }

    return {key, swapped};
}


double FirstPlayerEquityCache::getEquity(
    span<const Hand> hands,
    span<const uint8_t> community_cards,
    size_t player_index
) const {
    if (hands.size() != 2) {
        throw invalid_argument("FirstPlayerEquityCache::getEquity: hands size must be 2");
    }
    if (player_index >= hands.size()) {
        throw invalid_argument("FirstPlayerEquityCache::getEquity: player_index out of range");
    }

    double first_player_equity = getFirstPlayerEquity(hands[0], hands[1], community_cards);
    return player_index == 0 ? first_player_equity : 1.0 - first_player_equity;
}


vector<double> FirstPlayerEquityCache::getEquity(
    span<const Hand> hands,
    span<const uint8_t> community_cards
) const {
    if (hands.size() != 2) {
        throw invalid_argument("FirstPlayerEquityCache::getEquity: hands size must be 2");
    }
    double eq0 = getFirstPlayerEquity(hands[0], hands[1], community_cards);
    return {eq0, 1.0 - eq0};
}

double FirstPlayerEquityCache::getEquityFirstPlayer(
    const Hand& first_player,
    const Hand& second_player,
    span<const uint8_t> community_cards
) const {
    return getFirstPlayerEquity(first_player, second_player, community_cards);
}
