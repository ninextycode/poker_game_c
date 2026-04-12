#include "hand_data/card.h"
#include "hand_data/hand.h"
#include "round_view/canonical_form_cards.h"
#include "solver/round_cards/card_sampler.h"

#include <CLI/CLI.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <numeric>
#include <random>
#include <sstream>
#include <string>
#include <vector>

using namespace std;

namespace {

struct ScenarioPack {
    uint8_t n{};
    uint8_t k{};
    array<uint8_t, 23> bytes{};
};

bool sameRelabeled(
    const CanonicalFormCards::RelabeledHandsAndBoard& a,
    const CanonicalFormCards::RelabeledHandsAndBoard& b
) {
    if (a.community_cards != b.community_cards) {
        return false;
    }
    if (a.hands.size() != b.hands.size()) {
        return false;
    }
    for (size_t i = 0; i < a.hands.size(); ++i) {
        if (a.hands[i].hand != b.hands[i].hand) {
            return false;
        }
        if (a.hands[i].hand_id != b.hands[i].hand_id) {
            return false;
        }
        if (a.hands[i].original_index != b.hands[i].original_index) {
            return false;
        }
    }
    return true;
}

/** Uniform full deal via CardSampler with all-nullopt ranges (`n` may be 0: board only). */
void sample_with_card_sampler(int n, int k, uint64_t deal_seed, ScenarioPack& out) {
    CardSampler sampler(n, deal_seed);
    vector<Hand> hands;
    array<uint8_t, 5> board{};
    sampler.sampleRoundCards(hands, board);
    for (int i = 0; i < n; ++i) {
        out.bytes[static_cast<size_t>(2 * i)] = hands[static_cast<size_t>(i)][0];
        out.bytes[static_cast<size_t>(2 * i + 1)] = hands[static_cast<size_t>(i)][1];
    }
    memcpy(out.bytes.data() + static_cast<size_t>(2 * n), board.data(), static_cast<size_t>(k));
}

void unpack(const ScenarioPack& p, vector<Hand>& hands, vector<uint8_t>& community) {
    hands.clear();
    hands.reserve(p.n);
    for (int i = 0; i < p.n; ++i) {
        hands.push_back({p.bytes[static_cast<size_t>(2 * i)], p.bytes[static_cast<size_t>(2 * i + 1)]});
    }
    community.clear();
    community.reserve(p.k);
    for (int i = 0; i < p.k; ++i) {
        community.push_back(p.bytes[static_cast<size_t>(2 * p.n + i)]);
    }
}

string format_original_readable(const vector<Hand>& hands, const vector<uint8_t>& board) {
    ostringstream o;
    for (size_t i = 0; i < hands.size(); ++i) {
        if (i != 0) {
            o << " | ";
        }
        o << "P" << i << ":"
          << Card::cardIndexToString(hands[i][0])
          << Card::cardIndexToString(hands[i][1]);
    }
    o << " | board:";
    for (uint8_t c : board) {
        o << ' ' << Card::cardIndexToString(c);
    }
    return o.str();
}

string format_original_ints(const vector<Hand>& hands, const vector<uint8_t>& board) {
    ostringstream o;
    for (size_t i = 0; i < hands.size(); ++i) {
        if (i != 0) {
            o << " | ";
        }
        o << "P" << i << ":(" << static_cast<int>(hands[i][0]) << ',' << static_cast<int>(hands[i][1])
          << ')';
    }
    o << " | board[";
    for (size_t i = 0; i < board.size(); ++i) {
        if (i != 0) {
            o << ',';
        }
        o << static_cast<int>(board[i]);
    }
    o << ']';
    return o.str();
}

string format_canonical_readable(const CanonicalFormCards::RelabeledHandsAndBoard& x) {
    ostringstream o;
    o << "hands[";
    for (size_t i = 0; i < x.hands.size(); ++i) {
        if (i != 0) {
            o << "; ";
        }
        const auto& rh = x.hands[i];
        o << Card::cardIndexToString(rh.hand[0]) << Card::cardIndexToString(rh.hand[1]) << " idx="
          << rh.original_index << " id=" << rh.hand_id;
    }
    o << "] board:";
    for (uint8_t c : x.community_cards) {
        o << ' ' << Card::cardIndexToString(c);
    }
    return o.str();
}

string format_canonical_ints(const CanonicalFormCards::RelabeledHandsAndBoard& x) {
    ostringstream o;
    o << "hands[";
    for (size_t i = 0; i < x.hands.size(); ++i) {
        if (i != 0) {
            o << "; ";
        }
        const auto& rh = x.hands[i];
        o << '(' << static_cast<int>(rh.hand[0]) << ',' << static_cast<int>(rh.hand[1])
          << " idx=" << rh.original_index << " id=" << rh.hand_id << ')';
    }
    o << "] board[";
    for (size_t i = 0; i < x.community_cards.size(); ++i) {
        if (i != 0) {
            o << ',';
        }
        o << static_cast<int>(x.community_cards[i]);
    }
    o << ']';
    return o.str();
}

struct BlockScenarioPack {
    vector<uint8_t> cards;
    vector<int> block_starts;
};

/** `m` in [0, 11]: random distinct cards when m > 0; random partition into1..m non-empty blocks when m > 0. */
BlockScenarioPack sample_block_scenario(mt19937_64& ueng, int m) {
    BlockScenarioPack s;
    if (m <= 0) {
        return s;
    }
    array<uint8_t, 52> deck{};
    iota(deck.begin(), deck.end(), 0);
    shuffle(deck.begin(), deck.end(), ueng);
    s.cards.assign(deck.begin(), deck.begin() + static_cast<ptrdiff_t>(m));

    uniform_int_distribution<int> dist_b(1, m);
    const int b = dist_b(ueng);
    if (b <= 1) {
        return s;
    }
    vector<int> cut_candidates(static_cast<size_t>(m - 1));
    iota(cut_candidates.begin(), cut_candidates.end(), 1);
    shuffle(cut_candidates.begin(), cut_candidates.end(), ueng);
    s.block_starts.reserve(static_cast<size_t>(b - 1));
    for (int i = 0; i < b - 1; ++i) {
        s.block_starts.push_back(cut_candidates[static_cast<size_t>(i)]);
    }
    sort(s.block_starts.begin(), s.block_starts.end());
    return s;
}

/** `m` distinct card indices; for `cardsToCanonicalForm` (block-based) trials. */
vector<uint8_t> sample_distinct_cards(mt19937_64& ueng, int m) {
    vector<uint8_t> out;
    if (m <= 0) {
        return out;
    }
    array<uint8_t, 52> deck{};
    iota(deck.begin(), deck.end(), 0);
    shuffle(deck.begin(), deck.end(), ueng);
    out.assign(deck.begin(), deck.begin() + static_cast<ptrdiff_t>(m));
    return out;
}

string format_block_starts_ints(const vector<int>& block_starts) {
    ostringstream o;
    o << '[';
    for (size_t i = 0; i < block_starts.size(); ++i) {
        if (i != 0) {
            o << ',';
        }
        o << block_starts[i];
    }
    o << ']';
    return o.str();
}

string format_cards_readable(const vector<uint8_t>& cards) {
    ostringstream o;
    for (size_t i = 0; i < cards.size(); ++i) {
        if (i != 0) {
            o << ' ';
        }
        o << Card::cardIndexToString(cards[i]);
    }
    return o.str();
}

string format_cards_ints(const vector<uint8_t>& cards) {
    ostringstream o;
    o << '[';
    for (size_t i = 0; i < cards.size(); ++i) {
        if (i != 0) {
            o << ',';
        }
        o << static_cast<int>(cards[i]);
    }
    o << ']';
    return o.str();
}

}  // namespace

int main(int argc, char** argv) {
    uint64_t runs = 100'000;
    uint64_t seed = random_device{}();

    CLI::App app{
        "Compare canonical helpers: hands+board, flat cardsToCanonicalForm, and card-blocks "
        "(_old vs current implementations)"};
    app.add_option("-n,--runs", runs, "Number of random trials")->default_val(100'000);
    app.add_option("-s,--seed", seed, "RNG seed (default: random_device)");
    int mismatch_samples = 3;
    string mismatch_path = "check_canonical_mismatches.txt";
    app.add_option("--mismatch-samples", mismatch_samples, "Log first N mismatches (0 = off)")
        ->default_val(3);
    app.add_option("--mismatch-out", mismatch_path, "Write first mismatch samples to this file")
        ->default_str("check_canonical_mismatches.txt");
    int players_min = 0;
    int players_max = 2;
    app.add_option("--players-min", players_min, "Inclusive min players per trial (CardSampler)")
        ->default_val(0);
    app.add_option("--players-max", players_max, "Inclusive max players per trial")
        ->default_val(2);
    CLI11_PARSE(app, argc, argv);

    if (players_min < 0 || players_max < players_min || players_max > 10) {
        cerr << "check_canonical: need 0 <= players-min <= players-max <= 10\n";
        return 2;
    }

    mt19937_64 ueng(seed);
    uniform_int_distribution<int> dist_n(players_min, players_max);
    uniform_int_distribution<int> dist_k(0, 5);

    vector<ScenarioPack> scenarios(runs);
    for (uint64_t r = 0; r < runs; ++r) {
        ScenarioPack& sc = scenarios[r];
        sc.n = static_cast<uint8_t>(dist_n(ueng));
        sc.k = static_cast<uint8_t>(dist_k(ueng));
        const uint64_t deal_seed = ueng();
        sample_with_card_sampler(sc.n, sc.k, deal_seed, sc);
    }

    uniform_int_distribution<int> dist_block_m(0, 11);
    vector<BlockScenarioPack> block_scenarios(runs);
    for (uint64_t r = 0; r < runs; ++r) {
        block_scenarios[r] = sample_block_scenario(ueng, dist_block_m(ueng));
    }

    // Sizes supported by `cardsToCanonicalForm` for both STAGE_DEPENDENT and STAGE_INDEPENDENT.
    constexpr array<int, 4> k_cards_to_canon_sizes{{2, 5, 6, 7}};
    uniform_int_distribution<int> dist_ctc(0, static_cast<int>(k_cards_to_canon_sizes.size()) - 1);
    vector<vector<uint8_t>> cards_to_canon_samples(runs);
    for (uint64_t r = 0; r < runs; ++r) {
        cards_to_canon_samples[r] =
            sample_distinct_cards(ueng, k_cards_to_canon_sizes[static_cast<size_t>(dist_ctc(ueng))]);
    }

    vector<Hand> hands;
    vector<uint8_t> community;

    uint64_t mismatches_dependent = 0;
    uint64_t mismatches_independent = 0;
    uint64_t cards_to_canon_mismatches_dependent = 0;
    uint64_t cards_to_canon_mismatches_independent = 0;
    uint64_t block_mismatches = 0;
    vector<string> mismatch_report;
    mismatch_report.reserve(
        mismatch_samples > 0 ? static_cast<size_t>(2 * mismatch_samples) : size_t{0}
    );

    for (uint64_t r = 0; r < runs; ++r) {
        unpack(scenarios[r], hands, community);

        for (const auto canon_type :
             {CanonicalFormCards::CanonicalFormType::STAGE_DEPENDENT,
              CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT}) {
            const auto out_old = CanonicalFormCards::handsAndBoardToCanonical_old(hands, community, canon_type);
            const auto out_new =
                CanonicalFormCards::handsAndBoardToCanonical(hands, community, canon_type);

            if (!sameRelabeled(out_old, out_new)) {
                if (canon_type == CanonicalFormCards::CanonicalFormType::STAGE_DEPENDENT) {
                    ++mismatches_dependent;
                } else {
                    ++mismatches_independent;
                }
                const uint64_t mismatch_index = mismatches_dependent + mismatches_independent;
                if (mismatch_samples > 0 && static_cast<int>(mismatch_index) <= mismatch_samples) {
                    const char* canon_label = canon_type == CanonicalFormCards::CanonicalFormType::STAGE_DEPENDENT
                        ? "stage_dependent"
                        : "stage_independent";
                    const string orig_readable = format_original_readable(hands, community);
                    const string orig_ints = format_original_ints(hands, community);
                    const string old_readable = format_canonical_readable(out_old);
                    const string old_ints = format_canonical_ints(out_old);
                    const string new_readable = format_canonical_readable(out_new);
                    const string new_ints = format_canonical_ints(out_new);
                    const uint64_t form_old =
                        CanonicalFormCards::getHandsAndBoardFormId(out_old.hands, out_old.community_cards);
                    const uint64_t form_new =
                        CanonicalFormCards::getHandsAndBoardFormId(out_new.hands, out_new.community_cards);
                    ostringstream rep;
                    rep << "--- mismatch #" << mismatch_index << " canon=" << canon_label << " run_index=" << r << " ---\n"
                        << "original readable: " << orig_readable << '\n'
                        << "original ints: " << orig_ints << '\n'
                        << "old (form_id=" << form_old << "): " << old_readable << '\n'
                        << "old ints: " << old_ints << '\n'
                        << "new (form_id=" << form_new << "): " << new_readable << '\n'
                        << "new ints: " << new_ints << '\n';
                    mismatch_report.push_back(rep.str());
                }
            }
        }
    }

    for (uint64_t r = 0; r < runs; ++r) {
        const vector<uint8_t>& flat = cards_to_canon_samples[r];
        {
            const auto canon_type = CanonicalFormCards::CanonicalFormType::STAGE_DEPENDENT;
            const auto out_old = CanonicalFormCards::cardsToCanonicalForm_old(flat, canon_type);
            const auto out_new = CanonicalFormCards::cardsToCanonicalForm(flat, canon_type);
            if (out_old != out_new) {
                ++cards_to_canon_mismatches_dependent;
                const uint64_t mismatch_index = cards_to_canon_mismatches_dependent
                    + cards_to_canon_mismatches_independent;
                if (mismatch_samples > 0 && static_cast<int>(mismatch_index) <= mismatch_samples) {
                    const uint64_t form_old = CanonicalFormCards::getCardsFormId(out_old.data(), out_old.size());
                    const uint64_t form_new = CanonicalFormCards::getCardsFormId(out_new.data(), out_new.size());
                    ostringstream rep;
                    rep << "--- cards_to_canonical mismatch #" << mismatch_index << " canon=stage_dependent run_index="
                        << r << " ---\n"
                        << "input readable: " << format_cards_readable(flat) << '\n'
                        << "input ints: " << format_cards_ints(flat) << '\n'
                        << "old (form_id=" << form_old << "): " << format_cards_readable(out_old) << '\n'
                        << "old ints: " << format_cards_ints(out_old) << '\n'
                        << "new (form_id=" << form_new << "): " << format_cards_readable(out_new) << '\n'
                        << "new ints: " << format_cards_ints(out_new) << '\n';
                    mismatch_report.push_back(rep.str());
                }
            }
        }
        {
            const auto canon_type = CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT;
            const auto out_old = CanonicalFormCards::cardsToCanonicalForm_old(flat, canon_type);
            const auto out_new = CanonicalFormCards::cardsToCanonicalForm(flat, canon_type);
            if (out_old != out_new) {
                ++cards_to_canon_mismatches_independent;
                const uint64_t mismatch_index = cards_to_canon_mismatches_dependent
                    + cards_to_canon_mismatches_independent;
                if (mismatch_samples > 0 && static_cast<int>(mismatch_index) <= mismatch_samples) {
                    const uint64_t form_old = CanonicalFormCards::getCardsFormId(out_old.data(), out_old.size());
                    const uint64_t form_new = CanonicalFormCards::getCardsFormId(out_new.data(), out_new.size());
                    ostringstream rep;
                    rep << "--- cards_to_canonical mismatch #" << mismatch_index << " canon=stage_independent run_index="
                        << r << " ---\n"
                        << "input readable: " << format_cards_readable(flat) << '\n'
                        << "input ints: " << format_cards_ints(flat) << '\n'
                        << "old (form_id=" << form_old << "): " << format_cards_readable(out_old) << '\n'
                        << "old ints: " << format_cards_ints(out_old) << '\n'
                        << "new (form_id=" << form_new << "): " << format_cards_readable(out_new) << '\n'
                        << "new ints: " << format_cards_ints(out_new) << '\n';
                    mismatch_report.push_back(rep.str());
                }
            }
        }
    }

    for (uint64_t r = 0; r < runs; ++r) {
        const BlockScenarioPack& bs = block_scenarios[r];
        const auto out_old =
            CanonicalFormCards::cardBlocksToCanonicalForm_old(bs.cards, bs.block_starts);
        const auto out_new =
            CanonicalFormCards::cardBlocksToCanonicalForm(bs.cards, bs.block_starts);
        if (out_old != out_new) {
            ++block_mismatches;
            const uint64_t mismatch_index = block_mismatches;
            if (mismatch_samples > 0 && static_cast<int>(mismatch_index) <= mismatch_samples) {
                const uint64_t form_old = CanonicalFormCards::getCardsFormId(out_old.data(), out_old.size());
                const uint64_t form_new = CanonicalFormCards::getCardsFormId(out_new.data(), out_new.size());
                ostringstream rep;
                rep << "--- card_blocks mismatch #" << mismatch_index << " run_index=" << r << " ---\n"
                    << "block_starts=" << format_block_starts_ints(bs.block_starts) << '\n'
                    << "cards readable: " << format_cards_readable(bs.cards) << '\n'
                    << "cards ints: " << format_cards_ints(bs.cards) << '\n'
                    << "old (form_id=" << form_old << "): " << format_cards_readable(out_old) << '\n'
                    << "old ints: " << format_cards_ints(out_old) << '\n'
                    << "new (form_id=" << form_new << "): " << format_cards_readable(out_new) << '\n'
                    << "new ints: " << format_cards_ints(out_new) << '\n';
                mismatch_report.push_back(rep.str());
            }
        }
    }

    auto t0 = chrono::high_resolution_clock::now();
    for (uint64_t r = 0; r < runs; ++r) {
        unpack(scenarios[r], hands, community);
        (void)CanonicalFormCards::handsAndBoardToCanonical_old(
            hands, community, CanonicalFormCards::CanonicalFormType::STAGE_DEPENDENT
        );
    }
    auto t1 = chrono::high_resolution_clock::now();
    for (uint64_t r = 0; r < runs; ++r) {
        unpack(scenarios[r], hands, community);
        (void)CanonicalFormCards::handsAndBoardToCanonical_old(
            hands, community, CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT
        );
    }
    auto t2 = chrono::high_resolution_clock::now();

    for (uint64_t r = 0; r < runs; ++r) {
        unpack(scenarios[r], hands, community);
        (void)CanonicalFormCards::handsAndBoardToCanonical(
            hands, community, CanonicalFormCards::CanonicalFormType::STAGE_DEPENDENT
        );
    }
    auto t3 = chrono::high_resolution_clock::now();
    for (uint64_t r = 0; r < runs; ++r) {
        unpack(scenarios[r], hands, community);
        (void)CanonicalFormCards::handsAndBoardToCanonical(
            hands, community, CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT
        );
    }
    auto t4 = chrono::high_resolution_clock::now();

    for (uint64_t r = 0; r < runs; ++r) {
        const BlockScenarioPack& bs = block_scenarios[r];
        (void)CanonicalFormCards::cardBlocksToCanonicalForm_old(bs.cards, bs.block_starts);
    }
    auto t5 = chrono::high_resolution_clock::now();
    for (uint64_t r = 0; r < runs; ++r) {
        const BlockScenarioPack& bs = block_scenarios[r];
        (void)CanonicalFormCards::cardBlocksToCanonicalForm(bs.cards, bs.block_starts);
    }
    auto t6 = chrono::high_resolution_clock::now();

    for (uint64_t r = 0; r < runs; ++r) {
        (void)CanonicalFormCards::cardsToCanonicalForm_old(
            cards_to_canon_samples[r], CanonicalFormCards::CanonicalFormType::STAGE_DEPENDENT
        );
    }
    auto t7 = chrono::high_resolution_clock::now();
    for (uint64_t r = 0; r < runs; ++r) {
        (void)CanonicalFormCards::cardsToCanonicalForm_old(
            cards_to_canon_samples[r], CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT
        );
    }
    auto t8 = chrono::high_resolution_clock::now();
    for (uint64_t r = 0; r < runs; ++r) {
        (void)CanonicalFormCards::cardsToCanonicalForm(
            cards_to_canon_samples[r], CanonicalFormCards::CanonicalFormType::STAGE_DEPENDENT
        );
    }
    auto t9 = chrono::high_resolution_clock::now();
    for (uint64_t r = 0; r < runs; ++r) {
        (void)CanonicalFormCards::cardsToCanonicalForm(
            cards_to_canon_samples[r], CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT
        );
    }
    auto t10 = chrono::high_resolution_clock::now();

    const double sec_old_dep = chrono::duration<double>(t1 - t0).count();
    const double sec_old_indep = chrono::duration<double>(t2 - t1).count();
    const double sec_cur_dep = chrono::duration<double>(t3 - t2).count();
    const double sec_cur_indep = chrono::duration<double>(t4 - t3).count();
    const double sec_blocks_old = chrono::duration<double>(t5 - t4).count();
    const double sec_blocks_cur = chrono::duration<double>(t6 - t5).count();
    const double sec_cards_old_dep = chrono::duration<double>(t7 - t6).count();
    const double sec_cards_old_indep = chrono::duration<double>(t8 - t7).count();
    const double sec_cards_cur_dep = chrono::duration<double>(t9 - t8).count();
    const double sec_cards_cur_indep = chrono::duration<double>(t10 - t9).count();

    cout << "runs=" << runs << " seed=" << seed << " players=[" << players_min << ',' << players_max
         << "] canon=both (stage_dependent+stage_independent per trial); "
         << "cards_to_canonical: sizes in {2,5,6,7} (dep+indep); "
         << "card_blocks: cards_per_trial in [0,11]\n";
    if (mismatch_samples > 0 && !mismatch_path.empty()) {
        cout << "mismatch_log=" << mismatch_path << " (first " << mismatch_samples << ")\n";
    }
    cout << "mismatches_dependent=" << mismatches_dependent
         << " mismatches_independent=" << mismatches_independent
         << " hands_mismatches_total=" << (mismatches_dependent + mismatches_independent) << '\n';
    cout << "card_blocks_mismatches=" << block_mismatches << '\n';
    cout << "cards_to_canonical_mismatches_dependent=" << cards_to_canon_mismatches_dependent
         << " cards_to_canonical_mismatches_independent=" << cards_to_canon_mismatches_independent
         << " cards_to_canonical_mismatches_total="
         << (cards_to_canon_mismatches_dependent + cards_to_canon_mismatches_independent) << '\n';
    cout << "time_hands_and_board_to_canonical_old_stage_dependent_s=" << sec_old_dep << '\n';
    cout << "time_hands_and_board_to_canonical_stage_dependent_s=" << sec_cur_dep << '\n';
    cout << "time_hands_and_board_to_canonical_old_stage_independent_s=" << sec_old_indep << '\n';
    cout << "time_hands_and_board_to_canonical_stage_independent_s=" << sec_cur_indep << '\n';
    cout << "time_card_blocks_old_s=" << sec_blocks_old << '\n';
    cout << "time_card_blocks_s=" << sec_blocks_cur << '\n';
    cout << "time_cards_to_canonical_old_stage_dependent_s=" << sec_cards_old_dep << '\n';
    cout << "time_cards_to_canonical_stage_dependent_s=" << sec_cards_cur_dep << '\n';
    cout << "time_cards_to_canonical_old_stage_independent_s=" << sec_cards_old_indep << '\n';
    cout << "time_cards_to_canonical_stage_independent_s=" << sec_cards_cur_indep << '\n';

    if (mismatch_samples > 0 && !mismatch_report.empty()) {
        cout << '\n';
        for (const string& chunk : mismatch_report) {
            cout << chunk;
        }
    }
    if (mismatch_samples > 0 && !mismatch_path.empty()) {
        ofstream mismatch_file(mismatch_path, ios::out | ios::trunc);
        for (const string& chunk : mismatch_report) {
            mismatch_file << chunk;
        }
    }

    const uint64_t any_hands = mismatches_dependent + mismatches_independent;
    const uint64_t any_cards_to_canon =
        cards_to_canon_mismatches_dependent + cards_to_canon_mismatches_independent;
    return (any_hands > 0 || block_mismatches > 0 || any_cards_to_canon > 0) ? 1 : 0;
}
