#include "hand_data/hand.h"
#include "round_view/canonical_form_cards.h"

#include <CLI/CLI.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <vector>

using namespace std;

namespace {

struct CanonRowHash {
    size_t operator()(array<uint8_t, 8> const& r) const noexcept {
        return static_cast<size_t>(CanonicalFormCards::getCardsFormId(r.data(), r.size()));
    }
};

using TurnCanonSet = unordered_set<array<uint8_t, 8>, CanonRowHash>;


/** Legacy input: 8-byte magic + u64 LE row count + rows × (2+2+3) card bytes. */
constexpr array<char, 8> k_flop_magic{{'2', 'P', 'F', 'C', 'A', 'N', 'v', '1'}};
constexpr size_t k_flop_header_bytes = k_flop_magic.size() + sizeof(uint64_t);
constexpr size_t k_flop_record_bytes = 7;

/** Same as count_player_states output: 2PFCANv3 + n_players + n_community + u64 count + rows. */
constexpr array<char, 8> k_turn_magic{{'2', 'P', 'F', 'C', 'A', 'N', 'v', '3'}};
constexpr int k_n_players = 2;
constexpr int k_n_community_turn = 4;
constexpr size_t k_turn_record_bytes = static_cast<size_t>(2 * k_n_players + k_n_community_turn);

uint64_t read_u64_le(istream& in) {
    uint64_t v = 0;
    for (int i = 0; i < 8; ++i) {
        char c{};
        if (!in.get(c)) {
            throw runtime_error("read_u64_le: short read");
        }
        v |= static_cast<uint64_t>(static_cast<unsigned char>(c)) << (8 * i);
    }
    return v;
}

void write_u64_le(ostream& o, uint64_t v) {
    for (int i = 0; i < 8; ++i) {
        o.put(static_cast<char>((v >> (8 * i)) & 0xff));
    }
}

/** Canonical packed row: h1[2], h2[2], board[4] after STAGE_INDEPENDENT relabel (same as count_player_states filter). */
array<uint8_t, 8> canonical_hu_turn_record(const Hand& h1, const Hand& h2, const vector<uint8_t>& board4) {
    const auto canon = CanonicalFormCards::handsAndBoardToCanonical(
        {h1, h2},
        board4,
        CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT
    );
    if (canon.hands.size() != 2 || canon.community_cards.size() != 4) {
        throw runtime_error("canonical_hu_turn_record: expected 2 hands and 4 board cards");
    }
    return {{
        canon.hands[0].hand[0],
        canon.hands[0].hand[1],
        canon.hands[1].hand[0],
        canon.hands[1].hand[1],
        canon.community_cards[0],
        canon.community_cards[1],
        canon.community_cards[2],
        canon.community_cards[3],
    }};
}

}  // namespace

int main(int argc, char** argv) {
    CLI::App app{
        "Stream 2PFCANv1 flop rows (one 7-byte record at a time), enumerate turn cards, dedupe by canonical "
        "HU+turn situation, write 2PFCANv3 (n_players=2, n_community=4) like count_player_states"
    };
    string path_str;
    string output_path;
    app.add_option("file", path_str, "Path to 2PFCANv1 flop binary")->required();
    app.add_option(
        "-o,--output",
        output_path,
        "Output 2PFCANv3 path (2 / 4 header bytes + u64 count + 8 bytes/row). Parent dirs created.")
        ->required();

    CLI11_PARSE(app, argc, argv);

    const filesystem::path path{path_str};
    error_code ec;
    const auto sz = filesystem::file_size(path, ec);
    if (ec) {
        cerr << "add_turn: cannot stat " << path << ": " << ec.message() << '\n';
        return 1;
    }

    ifstream in(path, ios::binary);
    if (!in) {
        cerr << "add_turn: cannot open " << path << '\n';
        return 1;
    }

    array<char, 8> magic{};
    in.read(magic.data(), static_cast<streamsize>(magic.size()));
    if (!in || magic != k_flop_magic) {
        cerr << "add_turn: bad magic (expected 2PFCANv1)\n";
        return 1;
    }

    uint64_t n = 0;
    try {
        n = read_u64_le(in);
    } catch (const exception& e) {
        cerr << "add_turn: " << e.what() << '\n';
        return 1;
    }

    const uint64_t expected_payload = n * k_flop_record_bytes;
    const uint64_t expected_file = k_flop_header_bytes + expected_payload;

    if (static_cast<uint64_t>(sz) != expected_file) {
        cerr << "add_turn: size mismatch: file is " << sz << " bytes, expected " << expected_file << '\n';
        return 1;
    }

    cout << "2PFCANv1 streaming: " << n << " flop rows, " << sz << " bytes (" << k_flop_record_bytes
         << " B/row from disk)\n";

    TurnCanonSet canon_set;
    canon_set.reserve(1u << 20);

    const uint64_t log_step = (n == 0) ? 1 : max<uint64_t>(1, n / 1000);

    for (uint64_t row = 0; row < n; ++row) {
        const uint64_t done = row + 1;
        if (row == 0 || done % log_step == 0 || done == n) {
            const int pct =
                (n > 0) ? static_cast<int>(lround(100.0 * static_cast<double>(done) / static_cast<double>(n)))
                          : 100;
            cerr << "[add_turn] progress " << done << '/' << n << " flop rows (" << pct << "%)\n";
        }

        array<uint8_t, k_flop_record_bytes> flop_row{};
        in.read(reinterpret_cast<char*>(flop_row.data()), static_cast<streamsize>(k_flop_record_bytes));
        if (!in || static_cast<size_t>(in.gcount()) != k_flop_record_bytes) {
            cerr << "add_turn: short read at flop row " << row << '\n';
            return 1;
        }

        for (size_t b = 0; b < flop_row.size(); ++b) {
            if (flop_row[b] >= 52) {
                cerr << "add_turn: invalid card ordinal " << static_cast<int>(flop_row[b]) << " at flop row "
                     << row << " byte " << b << '\n';
                return 1;
            }
        }

        const Hand h1{flop_row[0], flop_row[1]};
        const Hand h2{flop_row[2], flop_row[3]};
        const array<uint8_t, 3> flop{flop_row[4], flop_row[5], flop_row[6]};

        array<bool, 52> u{};
        u[h1[0]] = true;
        u[h1[1]] = true;
        u[h2[0]] = true;
        u[h2[1]] = true;
        u[flop[0]] = true;
        u[flop[1]] = true;
        u[flop[2]] = true;

        for (uint8_t turn = 0; turn < 52; ++turn) {
            if (u[turn]) {
                continue;
            }
            const vector<uint8_t> board4{flop[0], flop[1], flop[2], turn};
            const array<uint8_t, 8> rec = canonical_hu_turn_record(h1, h2, board4);
            canon_set.insert(rec);
        }
    }

    if (in.peek() != EOF) {
        cerr << "add_turn: trailing bytes after last flop row\n";
        return 1;
    }

    const uint64_t uniq = static_cast<uint64_t>(canon_set.size());
    cout << "unique canonical turn situations: " << uniq << " (from " << n << " flop rows)\n";

    const filesystem::path out_path{output_path};
    if (out_path.has_parent_path()) {
        filesystem::create_directories(out_path.parent_path());
    }
    ofstream out(out_path, ios::binary);
    if (!out) {
        cerr << "add_turn: cannot open output " << out_path << '\n';
        return 1;
    }

    out.write(k_turn_magic.data(), static_cast<streamsize>(k_turn_magic.size()));
    out.put(static_cast<char>(static_cast<unsigned char>(k_n_players)));
    out.put(static_cast<char>(static_cast<unsigned char>(k_n_community_turn)));
    write_u64_le(out, uniq);

    vector<array<uint8_t, 8>> rows(canon_set.begin(), canon_set.end());
    sort(rows.begin(), rows.end(), [](array<uint8_t, 8> const& a, array<uint8_t, 8> const& b) {
        const uint64_t ia = CanonicalFormCards::getCardsFormId(a.data(), a.size());
        const uint64_t ib = CanonicalFormCards::getCardsFormId(b.data(), b.size());
        return ia < ib;
    });

    for (array<uint8_t, 8> const& rec : rows) {
        out.write(reinterpret_cast<const char*>(rec.data()), static_cast<streamsize>(rec.size()));
    }
    out.close();
    if (!out) {
        cerr << "add_turn: write failed " << out_path << '\n';
        return 1;
    }

    cout << "wrote 2PFCANv3 (" << k_n_players << " players, " << k_n_community_turn << " community): " << out_path
         << " (" << uniq << " rows × " << k_turn_record_bytes << " bytes)\n";

    return 0;
}
