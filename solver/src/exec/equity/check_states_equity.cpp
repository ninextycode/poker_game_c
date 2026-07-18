#include "hand_data/card.h"
#include "hand_data/hand.h"
#include "round_view/canonical_form_cards.h"
#include "solver/serialization/binary_utils.h"

#include <CLI/CLI.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "ompeval/CardRange.h"
#include "ompeval/EquityCalculator.h"

using namespace std;

namespace {

constexpr array<char, 8> k_cards_magic{{'2', 'P', 'F', 'C', 'A', 'N', 'v', '3'}};
constexpr array<char, 8> k_flat_equity_magic{{'F', 'L', 'E', 'Q', 'T', 'B', 'L', '1'}};
constexpr size_t k_fleq_payload_offset = 8 + sizeof(uint64_t);  // magic + row count, then f32[]
constexpr double k_eq_tol = 1e-5;

/** All packed ids / `--exact-id` checks use this (not stage-dependent flop/turn/river blocks). */
constexpr CanonicalFormCards::CanonicalFormType k_canonical_form_type =
    CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT;

struct CardsFileInfo {
    uint64_t n_rows = 0;
    int n_players = 0;
    int n_community = 0;
    size_t record_bytes = 0;
    uint64_t cards_payload_offset = 0;
};

CardsFileInfo open_cards_at_payload(ifstream& in, const filesystem::path& path) {
    if (!in) {
        throw runtime_error("cannot open --cards-data: " + path.string());
    }
    BinaryUtils::readExpectMagic8(
        in,
        k_cards_magic,
        "cards file: bad magic (expected 2PFCANv3): " + path.string()
    );
    char n_players_c{};
    char n_community_c{};
    if (!in.get(n_players_c) || !in.get(n_community_c)) {
        throw runtime_error("cards file: short header: " + path.string());
    }
    const int n_players = static_cast<int>(static_cast<unsigned char>(n_players_c));
    const int n_community = static_cast<int>(static_cast<unsigned char>(n_community_c));
    if (n_players != 2) {
        throw runtime_error(
            "check_states_equity: only n_players=2 is supported (cards header has n_players="
            + to_string(n_players) + ")"
        );
    }
    if (n_community < 0 || n_community > 5 || 2 * n_players + n_community > 52) {
        throw runtime_error("cards file: invalid n_community / row size: " + path.string());
    }

    const uint64_t n = BinaryUtils::read<uint64_t>(in);
    if (!in) {
        throw runtime_error("cards file: failed to read row count: " + path.string());
    }
    const size_t rec = static_cast<size_t>(2 * n_players + n_community);

    const streampos data_start = in.tellg();
    in.seekg(0, ios::end);
    const streampos file_end = in.tellg();
    const auto payload_sz = static_cast<streamoff>(file_end) - static_cast<streamoff>(data_start);
    if (payload_sz < 0 || static_cast<uint64_t>(payload_sz) != n * rec) {
        throw runtime_error(
            "cards file: size mismatch for " + path.string() + " (expected " + to_string(n * rec)
                + " payload bytes)"
        );
    }
    in.clear();
    in.seekg(data_start);

    CardsFileInfo info;
    info.n_rows = n;
    info.n_players = n_players;
    info.n_community = n_community;
    info.record_bytes = rec;
    info.cards_payload_offset = static_cast<uint64_t>(static_cast<streamoff>(data_start));
    return info;
}

void validate_eq_header(ifstream& in, const filesystem::path& path, uint64_t expected_n) {
    if (!in) {
        throw runtime_error("cannot open --eq-data: " + path.string());
    }
    BinaryUtils::readExpectMagic8(
        in,
        k_flat_equity_magic,
        "eq file: bad magic (expected FLEQTBL1): " + path.string()
    );
    const uint64_t n = BinaryUtils::read<uint64_t>(in);
    if (!in) {
        throw runtime_error("eq file: short count: " + path.string());
    }
    if (n != expected_n) {
        throw runtime_error(
            "eq row count " + to_string(n) + " != cards row count " + to_string(expected_n) + " ("
            + path.string() + ")"
        );
    }
}

double equity_player0(const vector<Hand>& hands, const vector<uint8_t>& board) {
    vector<ompeval::CardRange> ranges;
    ranges.reserve(hands.size());
    for (const Hand& h : hands) {
        const vector<array<uint8_t, 2>> hv{{h[0], h[1]}};
        ranges.emplace_back(hv);
    }

    uint64_t board_mask = 0;
    for (uint8_t c : board) {
        board_mask |= ompeval::EquityCalculator::cardIdxToBitMask(c);
    }

    ompeval::EquityCalculator calculator;
    const uint64_t dead_cards = 0;
    const bool enumerate_all = true;
    const double update_interval = 0.2;
    const double stdev_target = 5e-5;
    const unsigned thread_count = 1;
    if (!calculator.start(
            ranges,
            board_mask,
            dead_cards,
            enumerate_all,
            stdev_target,
            nullptr,
            update_interval,
            thread_count
        )) {
        throw runtime_error("EquityCalculator::start failed");
    }
    calculator.wait();
    const ompeval::EquityCalculator::Results results = calculator.getResults();
    return results.equity[0];
}

string format_hand_hole(const Hand& h) {
    return Card::cardIndexToString(h[0]) + ' ' + Card::cardIndexToString(h[1]);
}

string format_board(const vector<uint8_t>& board) {
    if (board.empty()) {
        return {};
    }
    string s = Card::cardIndexToString(board[0]);
    for (size_t i = 1; i < board.size(); ++i) {
        s += ' ';
        s += Card::cardIndexToString(board[i]);
    }
    return s;
}

/** Packed id: `getCardsFormId` on `handsAndBoardToCanonical(..., k_canonical_form_type)` layout. */
uint64_t canonical_form_id_from_deal(const vector<Hand>& hands, const vector<uint8_t>& community) {
    const auto canon = CanonicalFormCards::handsAndBoardToCanonical(hands, community, k_canonical_form_type);
    const size_t pack_n = 4 + canon.community_cards.size();
    vector<uint8_t> packed(pack_n);
    packed[0] = canon.hands[0].hand[0];
    packed[1] = canon.hands[0].hand[1];
    packed[2] = canon.hands[1].hand[0];
    packed[3] = canon.hands[1].hand[1];
    for (size_t i = 0; i < canon.community_cards.size(); ++i) {
        packed[4 + i] = canon.community_cards[i];
    }
    return CanonicalFormCards::getCardsFormId(packed.data(), packed.size());
}

/** Inverse of `CanonicalFormCards::getCardsFormId` for fixed length (base-52, first card is high digit). */
vector<uint8_t> unpack_cards_form_id(uint64_t id, size_t n_cards) {
    vector<uint8_t> cards(n_cards);
    for (size_t i = n_cards; i-- > 0;) {
        cards[i] = static_cast<uint8_t>(id % 52ull);
        id /= 52ull;
    }
    if (id != 0) {
        throw runtime_error(
            "--exact-id: id does not fit " + to_string(n_cards) + " base-52 card slot(s) (value too large)"
        );
    }
    return cards;
}

void validate_exact_ids_are_canonical(const vector<uint64_t>& exact_ids, int n_community) {
    const size_t pack_n = static_cast<size_t>(4 + n_community);
    for (uint64_t form_id : exact_ids) {
        const vector<uint8_t> packed = unpack_cards_form_id(form_id, pack_n);
        for (uint8_t c : packed) {
            if (c >= 52) {
                throw runtime_error("--exact-id: invalid card ordinal in unpacked id " + to_string(form_id));
            }
        }
        unordered_set<uint8_t> seen(packed.begin(), packed.end());
        if (seen.size() != packed.size()) {
            throw runtime_error(
                "--exact-id: duplicate card in unpacked layout for id " + to_string(form_id)
                + " (ids must encode a valid deal)"
            );
        }

        vector<Hand> hands = {
            Hand{packed[0], packed[1]},
            Hand{packed[2], packed[3]},
        };
        vector<uint8_t> board(packed.begin() + 4, packed.end());

        if (!CanonicalFormCards::isCanonicalHandsAndBoard(hands, board, k_canonical_form_type)) {
            const auto canon = CanonicalFormCards::handsAndBoardToCanonical(hands, board, k_canonical_form_type);
            const vector<Hand> canon_hands{{canon.hands[0].hand, canon.hands[1].hand}};
            const uint64_t canonical_id = canonical_form_id_from_deal(canon_hands, canon.community_cards);
            ostringstream detail;
            detail << "--exact-id: " << form_id << " is not canonical (STAGE_INDEPENDENT, n_community=" << n_community
                   << "). Unpacked deal: P0=" << format_hand_hole(hands[0]) << " P1=" << format_hand_hole(hands[1]);
            if (!board.empty()) {
                detail << " board=" << format_board(board);
            }
            detail << ". Use canonical form id " << canonical_id << " (same packing as this tool).";
            throw runtime_error(detail.str());
        }
    }
    cerr << "[check_states_equity] --exact-id: canonical layout OK for " << exact_ids.size()
         << " id(s) (STAGE_INDEPENDENT, n_community=" << n_community << ")\n";
}

/** @return Count of --exact-id rows where file equity vs ompeval differ by more than `k_eq_tol`. */
uint64_t scan_print_by_canonical_form_id(
    ifstream& cards_in,
    ifstream& eq_in,
    const vector<uint64_t>& target_form_ids,
    const CardsFileInfo& cinfo,
    const string& cards_path,
    const string& eq_path
) {
    unordered_map<uint64_t, int> remaining;
    for (uint64_t id : target_form_ids) {
        ++remaining[id];
    }

    const size_t rec = cinfo.record_bytes;
    vector<uint8_t> row(rec);
    vector<Hand> hands(static_cast<size_t>(cinfo.n_players));
    vector<uint8_t> board(static_cast<size_t>(cinfo.n_community));

    cards_in.clear();
    cards_in.seekg(static_cast<streamoff>(cinfo.cards_payload_offset));
    eq_in.clear();
    eq_in.seekg(static_cast<streamoff>(k_fleq_payload_offset));
    if (!cards_in || !eq_in) {
        throw runtime_error("check_states_equity: seek to start of payload failed before --exact-id scan");
    }

    const uint64_t n_rows = cinfo.n_rows;
    const auto pct_done = [n_rows](uint64_t completed_rows) {
        if (n_rows == 0) {
            return 0.0;
        }
        return 100.0 * static_cast<double>(completed_rows) / static_cast<double>(n_rows);
    };
    // Frequent enough for huge files: first row, ~200 updates per full scan, capped spacing.
    const uint64_t log_step =
        (n_rows <= 1) ? 1ull : max<uint64_t>(1ull, min<uint64_t>(50'000ull, n_rows / 200));
    auto last_progress_log = chrono::steady_clock::now();
    constexpr auto k_progress_min_interval = chrono::milliseconds(400);

    cerr << "[check_states_equity] --exact-id: " << n_rows << " rows (canonical check per row is slow; progress at least every ~"
         << k_progress_min_interval.count() << "ms)\n";
    cerr.flush();

    uint64_t eq_mismatches = 0;
    for (uint64_t row_index = 0; row_index < n_rows && !remaining.empty(); ++row_index) {
        const auto now_loop = chrono::steady_clock::now();
        if (row_index == 0 || (now_loop - last_progress_log) >= k_progress_min_interval) {
            int pending = 0;
            for (const auto& e : remaining) {
                pending += e.second;
            }
            cerr << "[check_states_equity] --exact-id scan at row " << row_index << " / " << n_rows << " ("
                 << fixed << setprecision(2) << pct_done(row_index) << "%)" << defaultfloat
                 << " pending_lookups=" << pending << '\n';
            cerr.flush();
            last_progress_log = now_loop;
        }

        cards_in.read(reinterpret_cast<char*>(row.data()), static_cast<streamsize>(rec));
        if (!cards_in || static_cast<size_t>(cards_in.gcount()) != rec) {
            throw runtime_error(
                "cards file: truncated row at index " + to_string(row_index) + ": " + cards_path
            );
        }
        for (size_t j = 0; j < rec; ++j) {
            if (row[j] >= 52) {
                throw runtime_error("cards file: invalid card ordinal at row " + to_string(row_index));
            }
        }

        const uint8_t* p = row.data();
        size_t off = 0;
        for (int pi = 0; pi < cinfo.n_players; ++pi) {
            hands[static_cast<size_t>(pi)] = Hand{p[off], p[off + 1]};
            off += 2;
        }
        for (int b = 0; b < cinfo.n_community; ++b) {
            board[static_cast<size_t>(b)] = p[off + static_cast<size_t>(b)];
        }

        const float eq_file = BinaryUtils::read<float>(eq_in);
        if (!eq_in) {
            throw runtime_error("eq file: short read at row " + to_string(row_index) + ": " + eq_path);
        }

        const uint64_t form_id = canonical_form_id_from_deal(hands, board);
        const auto it = remaining.find(form_id);
        if (it != remaining.end() && it->second > 0) {
            const double eq_calc = equity_player0(hands, board);
            const double diff = fabs(static_cast<double>(eq_file) - eq_calc);
            const bool ok = diff <= k_eq_tol;

            cout << "[canonical_form_id=" << form_id << " row_index=" << row_index << "] P0=" << format_hand_hole(hands[0])
                 << " P1=" << format_hand_hole(hands[1]);
            if (cinfo.n_community > 0) {
                cout << " board=" << format_board(board);
            }
            cout << " | file_f32=" << scientific << setprecision(9) << static_cast<double>(eq_file)
                 << " ompeval=" << eq_calc << " abs_diff=" << diff;
            if (!ok) {
                cout << " MISMATCH";
                ++eq_mismatches;
            }
            cout << defaultfloat << '\n';

            if (--it->second == 0) {
                remaining.erase(it);
            }
        }

        const uint64_t done = row_index + 1;
        const auto now_end = chrono::steady_clock::now();
        const bool time_for_log = (now_end - last_progress_log) >= k_progress_min_interval;
        if (done == 1 || done == n_rows || (done % log_step == 0) || remaining.empty() || time_for_log) {
            int pending = 0;
            for (const auto& e : remaining) {
                pending += e.second;
            }
            cerr << "[check_states_equity] --exact-id scan progress " << done << " / " << n_rows << " ("
                 << fixed << setprecision(2) << pct_done(done) << "%)" << defaultfloat
                 << " pending_lookups=" << pending;
            if (remaining.empty()) {
                cerr << " (all targets found)";
            }
            cerr << '\n';
            cerr.flush();
            last_progress_log = now_end;
        }
    }

    if (!remaining.empty()) {
        ostringstream msg;
        msg << "--exact-id: canonical form id(s) not found in cards file (searched " << cinfo.n_rows << " rows):";
        for (const auto& [id, cnt] : remaining) {
            msg << ' ' << id << " (missing " << cnt << ')';
        }
        throw runtime_error(msg.str());
    }
    if (eq_mismatches == 0) {
        cerr << "[check_states_equity] --exact-id: file scan OK (all ids found; equities vs ompeval within tol="
             << k_eq_tol << ")\n";
    } else {
        cerr << "[check_states_equity] --exact-id: all ids found; FAILED " << eq_mismatches
             << " equity row(s) vs ompeval (tol=" << k_eq_tol << ")\n";
    }
    return eq_mismatches;
}

}  // namespace

int main(int argc, char** argv) {
    CLI::App app{
        "Verify FLEQTBL1 first-player equities against ompeval::EquityCalculator (enumerate) for the first "
        "-n rows of aligned 2PFCANv3 + FLEQTBL1 (same layout as compute_mph_data / compute_first_player_equity)"
    };
    string cards_path;
    string eq_path;
    uint64_t n_check = 10000;
    vector<uint64_t> exact_ids;
    app.add_option(
        "--cards-data",
        cards_path,
        "2PFCANv3 binary (same as compute_mph_data --cards-data)"
    )
        ->required();
    app.add_option(
        "--eq-data",
        eq_path,
        "FLEQTBL1 binary (same as compute_mph_data --eq-data)"
    )->required();
    app.add_option(
        "-n,--count",
        n_check,
        "Number of leading rows to verify (capped by file row count)"
    )->capture_default_str();
    app.add_option(
        "--exact-id",
        exact_ids,
        "Canonical form id(s): `getCardsFormId` on packed STAGE_INDEPENDENT `handsAndBoardToCanonical` (same as this tool). "
        "Scans the full cards+eq files until each id is found. Repeat flag or list multiple IDs after one flag. "
        "Use -n 0 to skip bulk scan."
    )
        ->expected(-1);

    CLI11_PARSE(app, argc, argv);

    setvbuf(stderr, nullptr, _IONBF, 0);

    ifstream cards_in(cards_path, ios::binary);
    const CardsFileInfo cinfo = open_cards_at_payload(cards_in, filesystem::path{cards_path});
    ifstream eq_in(eq_path, ios::binary);
    validate_eq_header(eq_in, filesystem::path{eq_path}, cinfo.n_rows);

    uint64_t exact_id_eq_mismatches = 0;
    if (!exact_ids.empty()) {
        cerr << "[check_states_equity] --exact-id: scanning for " << exact_ids.size()
             << " canonical form id(s)\n";
        validate_exact_ids_are_canonical(exact_ids, cinfo.n_community);
        exact_id_eq_mismatches =
            scan_print_by_canonical_form_id(cards_in, eq_in, exact_ids, cinfo, cards_path, eq_path);
        cards_in.clear();
        cards_in.seekg(static_cast<streamoff>(cinfo.cards_payload_offset));
        eq_in.clear();
        eq_in.seekg(static_cast<streamoff>(k_fleq_payload_offset));
        if (!cards_in || !eq_in) {
            throw runtime_error("check_states_equity: failed to rewind streams after --exact-id");
        }
    }

    const uint64_t to_check = min(n_check, cinfo.n_rows);
    if (to_check < n_check) {
        cerr << "[check_states_equity] note: requested " << n_check << " rows but file has " << cinfo.n_rows
             << "; checking " << to_check << '\n';
    } else {
        cerr << "[check_states_equity] checking first " << to_check << " of " << cinfo.n_rows
             << " rows (rec=" << cinfo.record_bytes << " bytes, n_community=" << cinfo.n_community << ")\n";
    }

    const size_t rec = cinfo.record_bytes;
    vector<uint8_t> row(rec);
    vector<Hand> hands(static_cast<size_t>(cinfo.n_players));
    vector<uint8_t> board(static_cast<size_t>(cinfo.n_community));

    uint64_t bad = 0;
    const uint64_t log_step = (to_check <= 1) ? 1ull : max<uint64_t>(1ull, to_check / 200);

    for (uint64_t i = 0; i < to_check; ++i) {
        const uint64_t done = i;
        if (done == to_check || done % log_step == 0) {
            cerr << "[check_states_equity] progress " << done << " / " << to_check;
            if (bad != 0) {
                cerr << " mismatches=" << bad;
            }
            cerr << '\n';
        }

        cards_in.read(reinterpret_cast<char*>(row.data()), static_cast<streamsize>(rec));
        if (!cards_in || static_cast<size_t>(cards_in.gcount()) != rec) {
            throw runtime_error(
                "cards file: truncated row at index " + to_string(i) + ": " + cards_path
            );
        }
        for (size_t j = 0; j < rec; ++j) {
            if (row[j] >= 52) {
                throw runtime_error("cards file: invalid card ordinal at row " + to_string(i));
            }
        }

        const uint8_t* p = row.data();
        size_t off = 0;
        for (int pi = 0; pi < cinfo.n_players; ++pi) {
            hands[static_cast<size_t>(pi)] = Hand{p[off], p[off + 1]};
            off += 2;
        }
        for (int b = 0; b < cinfo.n_community; ++b) {
            board[static_cast<size_t>(b)] = p[off + static_cast<size_t>(b)];
        }

        const float eq_file = BinaryUtils::read<float>(eq_in);
        if (!eq_in) {
            throw runtime_error("eq file: short read at row " + to_string(i) + ": " + eq_path);
        }

        const double eq_calc = equity_player0(hands, board);
        const double diff = fabs(static_cast<double>(eq_file) - eq_calc);
        if (diff > k_eq_tol) {
            ++bad;
            cerr << "[check_states_equity] MISMATCH row " << i << " file_f32=" << scientific << setprecision(9)
                 << static_cast<double>(eq_file) << " ompeval=" << eq_calc << " abs_diff=" << diff << defaultfloat
                 << '\n';
        }
    }

    if (bad != 0) {
        cerr << "[check_states_equity] FAILED: " << bad << " row(s) outside tolerance " << k_eq_tol << '\n';
        return 1;
    }
    if (exact_id_eq_mismatches != 0) {
        return 1;
    }
    if (to_check == 0 && !exact_ids.empty()) {
        cerr << "[check_states_equity] OK: bulk row check skipped (-n 0); --exact-id path completed above\n";
    } else {
        cerr << "[check_states_equity] OK: first " << to_check << " rows match (tol=" << k_eq_tol << ")\n";
    }
    return 0;
}
