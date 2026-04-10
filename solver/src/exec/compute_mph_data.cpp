#include "hand_data/hand.h"
#include "round_view/canonical_form_cards.h"

#include <CLI/CLI.hpp>

#include "include/pthash.hpp"

#include <essentials.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include <omp.h>

using namespace std;

namespace {

/** stderr heartbeat while PTHash runs (merge after \"search ends\" can be silent for many hours on slow disk). */
struct LogHeartbeat {
    explicit LogHeartbeat(chrono::minutes period = chrono::minutes(15))
        : stop_(false), period_(period), start_(chrono::steady_clock::now()) {
        worker_ = std::thread([this]() {
            while (!stop_.load(std::memory_order_relaxed)) {
                for (int s = 0;
                     s < static_cast<int>(period_.count() * 60) && !stop_.load(std::memory_order_relaxed);
                     ++s) {
                    std::this_thread::sleep_for(std::chrono::seconds(1));
                }
                if (stop_.load(std::memory_order_relaxed)) {
                    break;
                }
                const double sec =
                    chrono::duration<double>(chrono::steady_clock::now() - start_).count();
                std::cerr << "[compute_mph_data] heartbeat: PTHash still running, " << sec
                          << "s since build start (no PTHash lines after \"search ends\" until merge "
                             "finishes is normal)\n"
                          << std::flush;
            }
        });
    }
    ~LogHeartbeat() {
        stop_.store(true, std::memory_order_relaxed);
        if (worker_.joinable()) {
            worker_.join();
        }
    }
    LogHeartbeat(LogHeartbeat const&) = delete;
    LogHeartbeat& operator=(LogHeartbeat const&) = delete;

private:
    std::atomic<bool> stop_;
    chrono::minutes period_;
    chrono::steady_clock::time_point start_;
    std::thread worker_;
};

constexpr array<char, 8> k_cards_magic{{'2', 'P', 'F', 'C', 'A', 'N', 'v', '3'}};
constexpr array<char, 8> k_flat_equity_magic{{'F', 'L', 'E', 'Q', 'T', 'B', 'L', '1'}};
constexpr float k_dup_eq_tol = 1e-5f;

/** 128-bit hashes required when n > 2^30 (see pthash::util::check_hash_collision_probability). */
struct murmur_u128_key {
    typedef pthash::hash128 hash_type;
    static hash_type hash(uint64_t const& id, uint64_t seed) {
        return pthash::murmurhash2_128::hash(id, seed);
    }
};

using EquityMph = pthash::single_phf<murmur_u128_key, pthash::dictionary_dictionary, true>;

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

void write_f32_le(ostream& o, float v) {
    uint32_t u = 0;
    static_assert(sizeof(float) == sizeof(uint32_t));
    memcpy(&u, &v, sizeof(v));
    for (int i = 0; i < 4; ++i) {
        o.put(static_cast<char>((u >> (8 * i)) & 0xff));
    }
}

float read_f32_le(istream& in) {
    uint32_t u = 0;
    for (int i = 0; i < 4; ++i) {
        char c{};
        if (!in.get(c)) {
            throw runtime_error("read_f32_le: short read");
        }
        u |= static_cast<uint32_t>(static_cast<unsigned char>(c)) << (8 * i);
    }
    float f{};
    static_assert(sizeof(f) == sizeof(u));
    memcpy(&f, &u, sizeof(f));
    return f;
}

/**
 * Card-form id for MPH keys. Rows in the 2PFCANv3 file must already be in the same canonical layout that
 * `CanonicalFormCards::getCardsFormId` expects (no `handsAndBoardToCanonical` here).
 */
uint64_t cards_form_id_from_canonical_row(const vector<Hand>& hands, const vector<uint8_t>& board) {
    const size_t nh = hands.size();
    const size_t nb = board.size();
    vector<uint8_t> packed(2 * nh + nb);
    for (size_t i = 0; i < nh; ++i) {
        packed[2 * i] = hands[i][0];
        packed[2 * i + 1] = hands[i][1];
    }
    for (size_t i = 0; i < nb; ++i) {
        packed[2 * nh + i] = board[i];
    }
    return CanonicalFormCards::getCardsFormId(packed.data(), packed.size());
}

struct CardsFileInfo {
    uint64_t n_rows = 0;
    int n_players = 0;
    int n_community = 0;
    size_t record_bytes = 0;
};

/** Validate header and file size; seek to first payload byte. */
CardsFileInfo open_cards_at_payload(ifstream& in, const filesystem::path& path) {
    if (!in) {
        throw runtime_error("cannot open --cards-data: " + path.string());
    }
    array<char, 8> magic{};
    in.read(magic.data(), static_cast<streamsize>(magic.size()));
    if (!in || magic != k_cards_magic) {
        throw runtime_error("cards file: bad magic (expected 2PFCANv3): " + path.string());
    }
    char n_players_c{};
    char n_community_c{};
    if (!in.get(n_players_c) || !in.get(n_community_c)) {
        throw runtime_error("cards file: short header: " + path.string());
    }
    const int n_players = static_cast<int>(static_cast<unsigned char>(n_players_c));
    const int n_community = static_cast<int>(static_cast<unsigned char>(n_community_c));
    if (n_players != 2) {
        throw runtime_error(
            "compute_mph_data: only n_players=2 is supported (cards header has n_players="
                + to_string(n_players) + ")"
        );
    }
    if (n_community < 0 || n_community > 5 || 2 * n_players + n_community > 52) {
        throw runtime_error("cards file: invalid n_community / row size: " + path.string());
    }

    const uint64_t n = read_u64_le(in);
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
    return info;
}

uint64_t key_from_cards_row(
    const vector<uint8_t>& row,
    int n_players,
    int n_community,
    vector<Hand>& hands_buf,
    vector<uint8_t>& board_buf
) {
    const size_t rec = row.size();
    for (size_t j = 0; j < rec; ++j) {
        if (row[j] >= 52) {
            throw runtime_error("cards file: invalid card ordinal");
        }
    }
    const uint8_t* p = row.data();
    size_t off = 0;
    for (int pi = 0; pi < n_players; ++pi) {
        hands_buf[static_cast<size_t>(pi)] = Hand{p[off], p[off + 1]};
        off += 2;
    }
    for (int b = 0; b < n_community; ++b) {
        board_buf[static_cast<size_t>(b)] = p[off + static_cast<size_t>(b)];
    }
    return cards_form_id_from_canonical_row(hands_buf, board_buf);
}

/** Stage 1: stream all card rows and collect card-form ids (no full payload retained). */
vector<uint64_t> stage1_build_keys(const filesystem::path& path) {
    ifstream in(path, ios::binary);
    const CardsFileInfo info = open_cards_at_payload(in, path);
    const size_t rec = info.record_bytes;
    vector<uint8_t> row(rec);
    vector<Hand> hands(static_cast<size_t>(info.n_players));
    vector<uint8_t> board(static_cast<size_t>(info.n_community));
    vector<uint64_t> keys;
    keys.reserve(static_cast<size_t>(info.n_rows));

    const uint64_t n = info.n_rows;
    cerr << "[compute_mph_data] stage 1: reading cards — " << n << " rows × " << rec
         << " bytes/row\n";
    cerr.flush();
    const uint64_t log_step = (n <= 1) ? 1ull : max<uint64_t>(1ull, n / 25);
    const auto t_keys_start = chrono::steady_clock::now();

    for (uint64_t i = 0; i < n; ++i) {
        in.read(reinterpret_cast<char*>(row.data()), static_cast<streamsize>(rec));
        if (!in || static_cast<size_t>(in.gcount()) != rec) {
            throw runtime_error(
                "cards file: truncated row at index " + to_string(i) + ": " + path.string()
            );
        }
        keys.push_back(key_from_cards_row(row, info.n_players, info.n_community, hands, board));
        const uint64_t done = i + 1;
        if (done == n || (done % log_step == 0)) {
            const double pct =
                n ? (100.0 * static_cast<double>(done) / static_cast<double>(n)) : 100.0;
            const double elapsed_s =
                chrono::duration<double>(chrono::steady_clock::now() - t_keys_start).count();
            cerr << "[compute_mph_data] stage 1: keys " << done << " / " << n << " (" << fixed
                 << setprecision(1) << pct << "%) elapsed " << elapsed_s << "s\n"
                 << defaultfloat << setprecision(6);
            cerr.flush();
        }
    }
    if (in.peek() != EOF) {
        throw runtime_error("cards file: trailing data after rows: " + path.string());
    }
    return keys;
}

void validate_eq_header(ifstream& in, const filesystem::path& path, uint64_t expected_n) {
    if (!in) {
        throw runtime_error("cannot open --eq-data: " + path.string());
    }
    array<char, 8> magic{};
    in.read(magic.data(), static_cast<streamsize>(magic.size()));
    if (!in || magic != k_flat_equity_magic) {
        throw runtime_error("eq file: bad magic (expected FLEQTBL1): " + path.string());
    }
    const uint64_t n = read_u64_le(in);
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

/** Ensure cards row count and eq row count match an existing MPH's `num_keys()` (no full card scan). */
void validate_cards_eq_match_mph(
    const filesystem::path& cards_file,
    const filesystem::path& eq_file,
    uint64_t mph_num_keys
) {
    ifstream cards_in(cards_file, ios::binary);
    const CardsFileInfo cinfo = open_cards_at_payload(cards_in, cards_file);
    if (cinfo.n_rows != mph_num_keys) {
        throw runtime_error(
            "existing MPH num_keys (" + to_string(mph_num_keys) + ") != cards row count (" +
            to_string(cinfo.n_rows) + "); wrong mph.bin or cards file"
        );
    }
    ifstream eq_in(eq_file, ios::binary);
    validate_eq_header(eq_in, eq_file, cinfo.n_rows);
}

/** Stage 2: stream cards + eq side by side; fill table[mph(key)] without holding full inputs. */
void stage2_fill_table(
    const filesystem::path& cards_path,
    const filesystem::path& eq_path,
    EquityMph const& mph,
    vector<float>& table
) {
    vector<uint8_t> assigned(table.size(), 0);
    ifstream cards_in(cards_path, ios::binary);
    const CardsFileInfo cinfo = open_cards_at_payload(cards_in, cards_path);
    ifstream eq_in(eq_path, ios::binary);
    validate_eq_header(eq_in, eq_path, cinfo.n_rows);

    const size_t rec = cinfo.record_bytes;
    vector<uint8_t> row(rec);
    vector<Hand> hands(static_cast<size_t>(cinfo.n_players));
    vector<uint8_t> board(static_cast<size_t>(cinfo.n_community));

    for (uint64_t i = 0; i < cinfo.n_rows; ++i) {
        cards_in.read(reinterpret_cast<char*>(row.data()), static_cast<streamsize>(rec));
        if (!cards_in || static_cast<size_t>(cards_in.gcount()) != rec) {
            throw runtime_error(
                "cards file (stage 2): truncated row at index " + to_string(i) + ": " + cards_path.string()
            );
        }
        const uint64_t key = key_from_cards_row(row, cinfo.n_players, cinfo.n_community, hands, board);
        const float e = read_f32_le(eq_in);
        if (!eq_in) {
            throw runtime_error(
                "eq file (stage 2): short read at row " + to_string(i) + ": " + eq_path.string()
            );
        }
        const size_t idx = static_cast<size_t>(mph(key));
        if (idx >= table.size()) {
            throw runtime_error("MPH index out of range");
        }
        if (assigned[idx] == 0) {
            table[idx] = e;
            assigned[idx] = 1;
        } else {
            if (fabs(static_cast<double>(table[idx] - e)) > static_cast<double>(k_dup_eq_tol)) {
                throw runtime_error(
                    "duplicate MPH slot with inconsistent equity at input row " + to_string(i)
                );
            }
        }
    }
    if (cards_in.peek() != EOF) {
        throw runtime_error("cards file (stage 2): trailing data: " + cards_path.string());
    }
    if (eq_in.peek() != EOF) {
        throw runtime_error("eq file (stage 2): trailing garbage or wrong row count: " + eq_path.string());
    }
}

}  // namespace

int main(int argc, char** argv) {
    CLI::App app{
        "Build mph.bin + flat_equity.bin for EquityPrecompute::load from 2PFCANv3 situations (rows already "
        "canonical per CanonicalFormCards / getCardsFormId) and aligned FLEQTBL1 equities "
        "(e.g. compute_first_player_equity output)"
    };
    string cards_path;
    string eq_path;
    string out_dir = ".";
    string pthash_tmp_opt;
    optional<double> pthash_ram_gb;
    bool pthash_verbose = false;
    optional<string> existing_mph;
    app.add_option(
             "--cards-data",
             cards_path,
             "2PFCANv3 binary from count_player_states (canonical rows, not re-canonicalized here)"
    )
        ->required();
    app.add_option("--eq-data", eq_path, "FLEQTBL1 binary (magic + u64 n + n×f32), row-aligned with cards")->required();
    app.add_option("--out-dir", out_dir, "Directory for mph.bin and flat_equity.bin")->capture_default_str();
    app.add_option(
        "--pthash-tmp-dir",
        pthash_tmp_opt,
        "Scratch dir for PTHash external build (can use hundreds of GB). Default: <out-dir>/pthash_tmp"
    );
    app.add_option(
        "--pthash-ram-gb",
        pthash_ram_gb,
        "RAM budget for external PTHash (decimal GB = 1e9 bytes); omit for ~75% system RAM (PTHash default)"
    );
    app.add_flag(
        "--pthash-verbose",
        pthash_verbose,
        "Log PTHash external build progress (writes to stdout, not stderr)"
    );
    app.add_option(
        "--existing-mph",
        existing_mph,
        "Load this mph.bin and skip key scan / sort / PTHash; run streaming equity fill only. "
        "num_keys must match cards & eq row counts. Often same path as <out-dir>/mph.bin after a partial run."
    );

    CLI11_PARSE(app, argc, argv);

    // Redirected stderr is often fully buffered; avoid losing the last lines before SIGKILL/abort.
    setvbuf(stderr, nullptr, _IONBF, 0);
    if (pthash_verbose) {
        setvbuf(stdout, nullptr, _IONBF, 0);
    }

    const filesystem::path cards_file{cards_path};
    const filesystem::path eq_file{eq_path};
    const filesystem::path dir{out_dir};
    filesystem::create_directories(dir);
    const filesystem::path mph_path = dir / "mph.bin";

    EquityMph mph;

    if (existing_mph && !existing_mph->empty()) {
        const filesystem::path mph_load_path{*existing_mph};
        cerr << "[compute_mph_data] --existing-mph: loading " << mph_load_path << '\n';
        cerr.flush();
        essentials::load(mph, mph_load_path.string().c_str());
        validate_cards_eq_match_mph(cards_file, eq_file, mph.num_keys());
        cerr << "[compute_mph_data] MPH num_keys=" << mph.num_keys() << " (headers ok)\n";
        cerr.flush();
    } else {
        const filesystem::path pthash_tmp =
            pthash_tmp_opt.empty() ? dir / "pthash_tmp" : filesystem::path{pthash_tmp_opt};
        filesystem::create_directories(pthash_tmp);
        if (!filesystem::is_empty(pthash_tmp)) {
            throw runtime_error(
                "PTHash tmp dir must be empty (remove leftover files manually; nothing is deleted here): "
                + pthash_tmp.string()
            );
        }

        cerr << "[compute_mph_data] stage 1: scan cards, build keys + MPH\n";
        vector<uint64_t> keys = stage1_build_keys(cards_file);
        const uint64_t n_rows = static_cast<uint64_t>(keys.size());

        cerr << "[compute_mph_data] checking unique keys (sort, " << n_rows << " entries)...\n";
        cerr.flush();
        const auto t_sort_begin = chrono::steady_clock::now();
        std::sort(keys.begin(), keys.end());
        const double sort_seconds =
            chrono::duration<double>(chrono::steady_clock::now() - t_sort_begin).count();
        cerr << "[compute_mph_data] sort finished in " << sort_seconds << "s\n";
        cerr.flush();
        const auto dup_it = std::adjacent_find(keys.cbegin(), keys.cend());
        if (dup_it != keys.cend()) {
            throw runtime_error(
                "duplicate card-form id " + to_string(*dup_it) + "; refusing ambiguous mph input"
            );
        }

        pthash::build_configuration config;
        config.c = 6.0;
        config.alpha = 0.94;
        config.minimal_output = true;
        config.verbose_output = pthash_verbose;
        config.tmp_dir = pthash_tmp.string();
        if (pthash_ram_gb && *pthash_ram_gb > 0.0) {
            config.ram = static_cast<uint64_t>(*pthash_ram_gb * 1e9);
        }

        cerr << "[compute_mph_data] building PTHash MPH (" << n_rows
             << " keys, external memory; tmp=" << pthash_tmp
             << ", ram_budget_bytes=" << config.ram << ")\n";
        if (pthash_verbose) {
            cerr << "[compute_mph_data] note: --pthash-verbose sends progress to stdout\n";
        }
        cerr.flush();
        cerr << "[compute_mph_data] PTHash: after library prints \"search ends\", it still merges pilot "
                "files / writes free-slots; the next PTHash line is \" == search took ...\". That gap can "
                "last many hours on slow USB — heartbeats every 15min.\n";
        cerr.flush();
        const auto t_mph_begin = chrono::steady_clock::now();
        {
            LogHeartbeat heartbeat;
            try {
                // Split like single_phf::build_in_external_memory but release `keys` before encode.
                pthash::external_memory_builder_single_phf<murmur_u128_key> pthash_builder;
                (void)pthash_builder.build_from_keys(keys.begin(), keys.size(), config);
                cerr << "[compute_mph_data] PTHash build_from_keys returned; releasing keys before encode\n";
                cerr.flush();
                keys.clear();
                keys.shrink_to_fit();
                cerr << "[compute_mph_data] PTHash: starting in-memory encode (compress pilots / free slots "
                        "into mph object)\n";
                cerr.flush();
                const auto t_encode_begin = chrono::steady_clock::now();
                mph.build(pthash_builder, config);
                cerr << "[compute_mph_data] PTHash encode took "
                     << chrono::duration<double>(chrono::steady_clock::now() - t_encode_begin).count()
                     << "s; total MPH build "
                     << chrono::duration<double>(chrono::steady_clock::now() - t_mph_begin).count() << "s\n";
                cerr.flush();
            } catch (const std::exception& e) {
                cerr << "[compute_mph_data] PTHash build exception: " << e.what() << '\n';
                cerr.flush();
                throw;
            }
        }

        essentials::save(mph, mph_path.string().c_str());
        cerr << "[compute_mph_data] wrote " << mph_path << " (before equity table; safe to resume with "
                "--existing-mph if stage 2 fails)\n";
        cerr.flush();
    }

    cerr << "[compute_mph_data] stage 2: stream cards + eq into MPH-ordered table\n";
    vector<float> table(mph.num_keys(), 0.f);
    stage2_fill_table(cards_file, eq_file, mph, table);

    cerr << "[compute_mph_data] verify: second stream pass\n";
    int bad_fill = 0;
    {
        ifstream cards_in(cards_file, ios::binary);
        const CardsFileInfo cinfo = open_cards_at_payload(cards_in, cards_file);
        ifstream eq_in(eq_file, ios::binary);
        validate_eq_header(eq_in, eq_file, cinfo.n_rows);
        const size_t rec = cinfo.record_bytes;
        vector<uint8_t> row(rec);
        vector<Hand> hands(static_cast<size_t>(cinfo.n_players));
        vector<uint8_t> board(static_cast<size_t>(cinfo.n_community));
        for (uint64_t i = 0; i < cinfo.n_rows; ++i) {
            cards_in.read(reinterpret_cast<char*>(row.data()), static_cast<streamsize>(rec));
            if (!cards_in || static_cast<size_t>(cards_in.gcount()) != rec) {
                throw runtime_error("cards file (verify): truncated row: " + cards_file.string());
            }
            const uint64_t key = key_from_cards_row(row, cinfo.n_players, cinfo.n_community, hands, board);
            const float e = read_f32_le(eq_in);
            const size_t idx = static_cast<size_t>(mph(key));
            if (fabs(static_cast<double>(table.at(idx) - e)) > static_cast<double>(k_dup_eq_tol)) {
                ++bad_fill;
            }
        }
    }
    if (bad_fill != 0) {
        throw runtime_error("MPH table fill verification failed");
    }

    const filesystem::path flat_path = dir / "flat_equity.bin";

    ofstream flat_out(flat_path, ios::binary);
    if (!flat_out) {
        throw runtime_error("cannot open for write: " + flat_path.string());
    }
    flat_out.write(k_flat_equity_magic.data(), static_cast<streamsize>(k_flat_equity_magic.size()));
    write_u64_le(flat_out, static_cast<uint64_t>(table.size()));
    for (float v : table) {
        write_f32_le(flat_out, v);
    }
    flat_out.close();
    if (!flat_out) {
        throw runtime_error("write failed: " + flat_path.string());
    }
    cerr << "[compute_mph_data] wrote " << flat_path << " (" << table.size() << " f32)\n";

    return 0;
}
