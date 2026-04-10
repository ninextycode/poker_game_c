#include "hand_data/hand.h"

#include <CLI/CLI.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <deque>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "ompeval/EquityCalculator.h"
#include "ompeval/CardRange.h"

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#include "ompeval/HandEvaluator.h"
#include "ompeval/Hand.h"
#pragma GCC diagnostic pop

using namespace std;

namespace {

constexpr array<char, 8> k_input_magic{{'2', 'P', 'F', 'C', 'A', 'N', 'v', '3'}};
/** Same layout as benchmark_flops --flat-out / EquityPrecompute flat_equity.bin payload. */
constexpr array<char, 8> k_output_magic{{'F', 'L', 'E', 'Q', 'T', 'B', 'L', '1'}};

/** Per plan: cap in-flight input tasks (reader blocks when full). */
constexpr size_t k_input_queue_capacity = 1'000'000;
/** Bounded output queue so workers block if writer stalls (same order of magnitude). */
constexpr size_t k_output_queue_capacity = 1'000'000;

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

ompeval::Hand board_from_community_five(const array<uint8_t, 5>& community_cards) {
    ompeval::Hand board(ompeval::Hand::empty());
    for (int i = 0; i < 5; ++i) {
        board += ompeval::Hand(static_cast<unsigned>(community_cards[static_cast<size_t>(i)]));
    }
    return board;
}

/** Exact river (5 board cards) equity for player 0 — same idea as PlayerEquityStore::riverEquityFromHandEvaluator. */
double river_equity_player0_two_hands(
    ompeval::HandEvaluator& eval,
    const Hand& h0,
    const Hand& h1,
    const array<uint8_t, 5>& community_cards
) {
    const ompeval::Hand board = board_from_community_five(community_cards);
    const ompeval::Hand full0 =
        board + ompeval::Hand(static_cast<unsigned>(h0[0])) + ompeval::Hand(static_cast<unsigned>(h0[1]));
    const ompeval::Hand full1 =
        board + ompeval::Hand(static_cast<unsigned>(h1[0])) + ompeval::Hand(static_cast<unsigned>(h1[1]));
    const uint16_t r0 = eval.evaluate(full0);
    const uint16_t r1 = eval.evaluate(full1);
    if (r0 > r1) {
        return 1.0;
    }
    if (r1 > r0) {
        return 0.0;
    }
    return 0.5;
}

/** Turn (4 board cards): average river equity over all unused deck rivers — exact two-player all-in equity. */
double turn_equity_player0_two_hands(const Hand& h0, const Hand& h1, const array<uint8_t, 4>& community_cards) {
    bool used[52]{};
    for (int i = 0; i < 2; ++i) {
        used[h0[static_cast<size_t>(i)]] = true;
        used[h1[static_cast<size_t>(i)]] = true;
    }
    for (int i = 0; i < 4; ++i) {
        used[community_cards[static_cast<size_t>(i)]] = true;
    }
    ompeval::HandEvaluator eval;
    double sum = 0.0;
    int n_rivers = 0;
    array<uint8_t, 5> river_board{};
    for (int i = 0; i < 4; ++i) {
        river_board[static_cast<size_t>(i)] = community_cards[static_cast<size_t>(i)];
    }
    for (unsigned c = 0; c < 52; ++c) {
        if (used[c]) {
            continue;
        }
        river_board[4] = static_cast<uint8_t>(c);
        sum += river_equity_player0_two_hands(eval, h0, h1, river_board);
        ++n_rivers;
    }
    if (n_rivers == 0) {
        throw runtime_error("turn_equity_player0_two_hands: no river cards");
    }
    return sum / static_cast<double>(n_rivers);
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

struct InTask {
    bool sentinel = false;
    uint64_t index = 0;
    vector<uint8_t> row;
};

struct OutResult {
    uint64_t index = 0;
    float eq = 0.F;
};

template<typename T>
class BlockingQueue {
public:
    explicit BlockingQueue(size_t capacity) : cap_(capacity) {}

    void close() {
        {
            lock_guard<mutex> lk(mu_);
            closed_ = true;
        }
        not_empty_.notify_all();
        not_full_.notify_all();
    }

    /** Returns false if queue was closed before push completed. */
    bool push(T item) {
        unique_lock<mutex> lk(mu_);
        not_full_.wait(lk, [&] { return closed_ || q_.size() < cap_; });
        if (closed_) {
            return false;
        }
        q_.push_back(std::move(item));
        not_empty_.notify_one();
        return true;
    }

    /** Blocks until an item is available or the queue is closed and empty. */
    optional<T> pop() {
        unique_lock<mutex> lk(mu_);
        not_empty_.wait(lk, [&] { return closed_ || !q_.empty(); });
        if (q_.empty()) {
            return nullopt;
        }
        T x = std::move(q_.front());
        q_.pop_front();
        not_full_.notify_one();
        return x;
    }

    bool closed() const {
        lock_guard<mutex> lk(mu_);
        return closed_;
    }

    [[nodiscard]] size_t size() const {
        lock_guard<mutex> lk(mu_);
        return q_.size();
    }

    [[nodiscard]] size_t capacity() const noexcept { return cap_; }

private:
    const size_t cap_;
    deque<T> q_;
    mutable mutex mu_;
    condition_variable not_empty_;
    condition_variable not_full_;
    bool closed_ = false;
};

struct PipelineError {
    atomic<bool> failed{false};
    mutable mutex err_mu;
    exception_ptr err{};

    void set_exception(exception_ptr p) noexcept {
        bool expected = false;
        if (failed.compare_exchange_strong(expected, true, memory_order_acq_rel)) {
            lock_guard<mutex> lk(err_mu);
            err = std::move(p);
        }
    }

    [[nodiscard]] bool has_error() const noexcept { return failed.load(memory_order_acquire); }

    void rethrow_if_set() const {
        exception_ptr p;
        {
            lock_guard<mutex> lk(err_mu);
            p = err;
        }
        if (p) {
            rethrow_exception(p);
        }
    }
};

float equity_for_row_bytes(
    const vector<uint8_t>& rowbuf,
    int n_players,
    int n_community,
    vector<Hand>& hands,
    vector<uint8_t>& board
) {
    size_t off = 0;
    for (int pi = 0; pi < n_players; ++pi) {
        hands[static_cast<size_t>(pi)] = Hand{rowbuf[off], rowbuf[off + 1]};
        off += 2;
    }
    for (int b = 0; b < n_community; ++b) {
        board[static_cast<size_t>(b)] = rowbuf[off + static_cast<size_t>(b)];
    }
    if (n_players == 2 && n_community == 5) {
        array<uint8_t, 5> b5{};
        for (int i = 0; i < 5; ++i) {
            b5[static_cast<size_t>(i)] = board[static_cast<size_t>(i)];
        }
        ompeval::HandEvaluator eval;
        return static_cast<float>(
            river_equity_player0_two_hands(eval, hands[0], hands[1], b5)
        );
    }
    if (n_players == 2 && n_community == 4) {
        array<uint8_t, 4> b4{};
        for (int i = 0; i < 4; ++i) {
            b4[static_cast<size_t>(i)] = board[static_cast<size_t>(i)];
        }
        return static_cast<float>(turn_equity_player0_two_hands(hands[0], hands[1], b4));
    }
    return static_cast<float>(equity_player0(hands, board));
}

}  // namespace

int main(int argc, char** argv) {
    CLI::App app{
        "Compute first-player (all-in) equity for each row of count_player_states 2PFCANv3; writes FLEQTBL1: "
        "magic + u64 count + n × f32le in the same order as the input rows. "
        "Pipelined: 1 reader + (hardware_concurrency-2) workers + 1 writer; bounded queues (1M input cap); "
        "no full input/output arrays in memory."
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

    int hc = static_cast<int>(thread::hardware_concurrency());
    if (hc <= 0) {
        hc = 1;
    }
    const int worker_count = max(1, hc - 2);

    cerr << "[compute_first_player_equity_stream] start: input=\"" << input_path << "\" output=\"" << output_path
         << "\" pipeline: reader=1 workers=" << worker_count << " writer=1"
         << " (hw_concurrency=" << thread::hardware_concurrency() << ")\n";
    cerr << "[compute_first_player_equity_stream] queue caps: input_max_tasks=" << k_input_queue_capacity
         << " output_max_results=" << k_output_queue_capacity << '\n';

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
            "compute_first_player_equity_stream: only n_players=2 is supported (header has n_players="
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

    cerr << "[compute_first_player_equity_stream] input validated: n_players=" << n_players
         << " n_community=" << n_community << " rows=" << n << " bytes/row=" << k_record_in
         << " payload_bytes=" << (n * k_record_in) << '\n';
    cerr << "[compute_first_player_equity_stream] writing output header (FLEQTBL1 + row count); "
         << "equities follow in row order via writer thread\n";

    out.write(k_output_magic.data(), static_cast<streamsize>(k_output_magic.size()));
    write_u64_le(out, n);
    if (!out) {
        throw runtime_error("failed to write output header");
    }
    out.flush();

    constexpr uint64_t k_progress_divisor = 400;
    const uint64_t log_step = (n == 0) ? 1 : max<uint64_t>(1, n / k_progress_divisor);
    uint64_t next_log_at = log_step;

    cerr << "[compute_first_player_equity_stream] computing equities (progress every ~0.25%, log_step_rows="
         << log_step << ")\n";

    const auto t0 = chrono::steady_clock::now();

    BlockingQueue<InTask> in_q(k_input_queue_capacity);
    BlockingQueue<OutResult> out_q(k_output_queue_capacity);
    PipelineError pipe_err;

    thread reader_th;
    vector<thread> worker_th;
    thread writer_th;

    reader_th = thread([&] {
        try {
            vector<uint8_t> rowbuf(k_record_in);
            for (uint64_t i = 0; i < n; ++i) {
                if (pipe_err.has_error()) {
                    break;
                }
                in.read(reinterpret_cast<char*>(rowbuf.data()), static_cast<streamsize>(rowbuf.size()));
                if (!in || static_cast<size_t>(in.gcount()) != rowbuf.size()) {
                    throw runtime_error("truncated input at row " + to_string(i));
                }
                for (size_t j = 0; j < rowbuf.size(); ++j) {
                    if (rowbuf[j] >= 52) {
                        throw runtime_error(
                            "invalid card ordinal in row " + to_string(i) + " at byte " + to_string(j)
                        );
                    }
                }
                InTask task;
                task.index = i;
                task.row = rowbuf;
                if (!in_q.push(std::move(task))) {
                    return;
                }
            }
            for (int w = 0; w < worker_count; ++w) {
                if (pipe_err.has_error()) {
                    break;
                }
                InTask sent;
                sent.sentinel = true;
                if (!in_q.push(std::move(sent))) {
                    return;
                }
            }
        } catch (...) {
            pipe_err.set_exception(current_exception());
            in_q.close();
            out_q.close();
        }
    });

    for (int w = 0; w < worker_count; ++w) {
        worker_th.emplace_back([&, n_players, n_community] {
            vector<Hand> hands(static_cast<size_t>(n_players));
            vector<uint8_t> board(static_cast<size_t>(n_community));
            try {
                while (true) {
                    optional<InTask> opt = in_q.pop();
                    if (!opt) {
                        break;
                    }
                    InTask task = std::move(*opt);
                    if (task.sentinel) {
                        break;
                    }
                    const float eq = equity_for_row_bytes(task.row, n_players, n_community, hands, board);
                    OutResult res{.index = task.index, .eq = eq};
                    if (!out_q.push(std::move(res))) {
                        return;
                    }
                }
            } catch (...) {
                pipe_err.set_exception(current_exception());
                in_q.close();
                out_q.close();
            }
        });
    }

    writer_th = thread([&] {
        unordered_map<uint64_t, float> pending;
        uint64_t next_write = 0;
        try {
            while (next_write < n) {
                optional<OutResult> opt = out_q.pop();
                if (!opt) {
                    pipe_err.rethrow_if_set();
                    throw runtime_error("output queue closed before all rows were written");
                }
                pending[opt->index] = opt->eq;
                while (pending.contains(next_write)) {
                    const float eqw = pending[next_write];
                    pending.erase(next_write);
                    write_f32_le(out, eqw);
                    if (!out) {
                        throw runtime_error("failed to write equity at row " + to_string(next_write));
                    }
                    ++next_write;
                    if (next_write >= next_log_at || next_write == n) {
                        const auto now = chrono::steady_clock::now();
                        const double elapsed_s = chrono::duration<double>(now - t0).count();
                        const double pct = n == 0 ? 100.0
                                                  : 100.0 * static_cast<double>(next_write) / static_cast<double>(n);
                        cerr << "[compute_first_player_equity_stream] progress " << next_write << '/' << n << " ("
                             << fixed << setprecision(2) << pct << "%) elapsed_s=" << setprecision(6) << elapsed_s
                             << " n_community=" << n_community << " in_q=" << in_q.size() << '/' << in_q.capacity()
                             << " out_q=" << out_q.size() << '/' << out_q.capacity() << '\n';
                        out.flush();
                        while (next_log_at <= next_write) {
                            next_log_at += log_step;
                        }
                    }
                }
            }
        } catch (...) {
            pipe_err.set_exception(current_exception());
            in_q.close();
            out_q.close();
        }
    });

    reader_th.join();
    for (thread& t : worker_th) {
        t.join();
    }
    writer_th.join();

    pipe_err.rethrow_if_set();

    out.close();
    const auto t1 = chrono::steady_clock::now();
    cerr << "[compute_first_player_equity_stream] done: wrote " << n
         << " f32 values to " << out_file
         << " total_s=" << chrono::duration<double>(t1 - t0).count() << '\n';
    return 0;
}
