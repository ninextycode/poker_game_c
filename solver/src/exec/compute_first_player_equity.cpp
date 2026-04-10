#include "hand_data/hand.h"

#include <CLI/CLI.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <string>
#include <vector>

#include <omp.h>

#include "ompeval/EquityCalculator.h"
#include "ompeval/CardRange.h"

using namespace std;

namespace {

constexpr array<char, 8> k_input_magic{{'2', 'P', 'F', 'C', 'A', 'N', 'v', '3'}};
/** Same layout as benchmark_flops --flat-out / EquityPrecompute flat_equity.bin payload. */
constexpr array<char, 8> k_output_magic{{'F', 'L', 'E', 'Q', 'T', 'B', 'L', '1'}};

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
    double update_interval = 0.2;
    double stdev_target = 5e-5;
    unsigned thread_count = 1;
    if (!calculator.start(
        ranges, board_mask,
        dead_cards, enumerate_all,
        stdev_target, nullptr,
        update_interval, thread_count
    )) {
        throw runtime_error("EquityCalculator::start failed");
    }
    calculator.wait();
    const ompeval::EquityCalculator::Results results = calculator.getResults();
    return results.equity[0];
}

}  // namespace

int main(int argc, char** argv) {
    CLI::App app{
        "Compute first-player (all-in) equity for each row of count_player_states 2PFCANv3; writes FLEQTBL1: "
        "magic + u64 count + n × f32le in the same order as the input rows"
    };
    string input_path;
    string output_path = "first_player_equity.bin";
    app.add_option(
        "input",
        input_path,
        "Canonical situations from count_player_states (2PFCANv3; n_players must be 2)")
        ->required();
    app.add_option(
        "-o,--output",
        output_path,
        "Output binary (FLEQTBL1 header + one f32 per input situation, row order preserved)"
    )->capture_default_str();

    CLI11_PARSE(app, argc, argv);

    ifstream in(input_path, ios::binary);
    if (!in) {
        throw runtime_error("cannot open input: " + input_path);
    }

    array<char, 8> magic{};
    in.read(magic.data(), static_cast<streamsize>(magic.size()));
    if (!in || magic != k_input_magic) {
        throw runtime_error("input magic mismatch (expected 2PFCANv3)");
    }
    char n_players_c{};
    char n_community_c{};
    if (!in.get(n_players_c) || !in.get(n_community_c)) {
        throw runtime_error("failed to read n_players / n_community");
    }
    const int n_players = static_cast<int>(static_cast<unsigned char>(n_players_c));
    const int n_community = static_cast<int>(static_cast<unsigned char>(n_community_c));
    if (n_players != 2) {
        throw runtime_error(
            "compute_first_player_equity: only n_players=2 is supported (header has n_players="
                + to_string(n_players) + ")"
        );
    }
    if (n_community < 0 || n_community > 5) {
        throw runtime_error("invalid n_community in input");
    }
    if (2 * n_players + n_community > 52) {
        throw runtime_error("row card count in header exceeds deck size");
    }

    const uint64_t n = read_u64_le(in);
    if (!in) {
        throw runtime_error("failed to read entry count");
    }

    const size_t k_record_in = static_cast<size_t>(2 * n_players + n_community);

    const streampos data_start = in.tellg();
    in.seekg(0, ios::end);
    const streampos file_end = in.tellg();
    const auto payload_sz = static_cast<streamoff>(file_end) - static_cast<streamoff>(data_start);
    if (payload_sz < 0 || static_cast<uint64_t>(payload_sz) != n * k_record_in) {
        throw runtime_error(
            "input size mismatch: expected " + to_string(n * k_record_in) + " payload bytes, got "
            + to_string(static_cast<long long>(payload_sz)));
    }
    in.clear();
    in.seekg(data_start);

    const filesystem::path out_file{output_path};
    if (out_file.has_parent_path()) {
        filesystem::create_directories(out_file.parent_path());
    }
    ofstream out(out_file, ios::binary);
    if (!out) {
        throw runtime_error("cannot open output: " + out_file.string());
    }

    vector<uint8_t> payload(n * k_record_in);
    in.read(reinterpret_cast<char*>(payload.data()), static_cast<streamsize>(payload.size()));
    if (!in || static_cast<size_t>(in.gcount()) != payload.size()) {
        throw runtime_error("truncated input payload");
    }
    for (size_t j = 0; j < payload.size(); ++j) {
        if (payload[j] >= 52) {
            throw runtime_error("invalid card ordinal in payload at byte " + to_string(j));
        }
    }

    vector<float> eq_f32(static_cast<size_t>(n));

    const uint64_t log_step = (n == 0) ? 1 : max<uint64_t>(1, n / 50);
    atomic<uint64_t> equity_done{0};

    mutex err_mutex;
    string err_storage;
    atomic<bool> has_err{false};

    #pragma omp parallel for schedule(dynamic)
    for (uint64_t i = 0; i < n; ++i) {
        const uint8_t* p = payload.data() + i * k_record_in;
        vector<Hand> hands(static_cast<size_t>(n_players));
        size_t off = 0;
        for (int pi = 0; pi < n_players; ++pi) {
            hands[static_cast<size_t>(pi)] = Hand{p[off], p[off + 1]};
            off += 2;
        }
        vector<uint8_t> board(static_cast<size_t>(n_community));
        for (int b = 0; b < n_community; ++b) {
            board[static_cast<size_t>(b)] = p[off + static_cast<size_t>(b)];
        }

        try {
            eq_f32[static_cast<size_t>(i)] = static_cast<float>(equity_player0(hands, board));

            const uint64_t done = equity_done.fetch_add(1, memory_order_relaxed) + 1;
            if (done % log_step == 0 || done == n) {
                #pragma omp critical(compute_first_player_equity_log)
                {
                    const int pct = static_cast<int>(
                        lround(100.0 * static_cast<double>(done) / static_cast<double>(n)));
                    cerr << "[compute_first_player_equity] progress " << done << '/' << n << " (" << pct
                         << "%) n_community=" << n_community << '\n';
                }
            }
        } catch (const exception& e) {
            if (!has_err.exchange(true)) {
                lock_guard<mutex> lock(err_mutex);
                err_storage = e.what();
            }
        } catch (...) {
            if (!has_err.exchange(true)) {
                lock_guard<mutex> lock(err_mutex);
                err_storage = "unknown error in parallel equity";
            }
        }
    }

    if (has_err) {
        throw runtime_error(err_storage.empty() ? "parallel equity failed" : err_storage);
    }

    out.write(k_output_magic.data(), static_cast<streamsize>(k_output_magic.size()));
    write_u64_le(out, n);
    for (uint64_t i = 0; i < n; ++i) {
        write_f32_le(out, eq_f32[static_cast<size_t>(i)]);
    }
    out.close();

    cerr << "[compute_first_player_equity] wrote " << n << " f32 values (FLEQTBL1) to " << out_file << '\n';
    return 0;
}
