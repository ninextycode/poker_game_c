#include "hand_data/card.h"
#include "hand_data/hand.h"
#include "round_view/canonical_form_cards.h"
#include "solver/round_cards/card_sampler.h"
#include "solver/round_cards/equity_precompute.h"

#include <CLI/CLI.hpp>

#include <ompeval/Constants.h>

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#include <ompeval/CardRange.h>
#include <ompeval/EquityCalculator.h>
#include <ompeval/HandEvaluator.h>
#include <ompeval/Hand.h>
#pragma GCC diagnostic pop

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <unistd.h>

using namespace std;

namespace {

constexpr int k_default_n_samples = 100'000;
constexpr int k_max_verify_reports = 10;
constexpr float k_tol = 1e-5f;
/** Relaxed verify tolerance when loading `flat_equity_f16.bin` (half precision storage). */
constexpr float k_tol_f16 = 1e-3f;
/** Default verify tolerance when loading `flat_equity_u16.bin` (quantized ratio storage). */
constexpr float k_tol_u16 = 1e-4f;

uint64_t canonical_board_packed_id(
    const Hand& p0,
    const Hand& p1,
    const vector<uint8_t>& board_cards
) {
    const Hand hu_hands[2] = {p0, p1};
    const auto canon = CanonicalFormCards::handsAndBoardToCanonical(
        span<const Hand>(hu_hands),
        span<const uint8_t>(board_cards),
        CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT
    );
    array<uint8_t, 8> packed{};
    packed[0] = canon.hands[0].hand[0];
    packed[1] = canon.hands[0].hand[1];
    packed[2] = canon.hands[1].hand[0];
    packed[3] = canon.hands[1].hand[1];
    for (size_t i = 0; i < canon.community_cards.size(); ++i) {
        packed[4 + i] = canon.community_cards[i];
    }
    return CanonicalFormCards::getCardsFormId(packed.data(), 4 + canon.community_cards.size());
}

void print_hu_board_line(
    string_view line_prefix,
    const Hand& p0,
    const Hand& p1,
    span<const uint8_t> board_cards
) {
    cout << line_prefix << " p0=" << Card::cardIndexToString(p0[0]) << ' '
         << Card::cardIndexToString(p0[1]) << " (" << static_cast<int>(p0[0]) << ','
         << static_cast<int>(p0[1]) << ") p1=" << Card::cardIndexToString(p1[0]) << ' '
         << Card::cardIndexToString(p1[1]) << " (" << static_cast<int>(p1[0]) << ','
         << static_cast<int>(p1[1]) << ") board (" << board_cards.size() << "):";
    for (uint8_t c : board_cards) {
        cout << ' ' << Card::cardIndexToString(c) << '(' << static_cast<int>(c) << ')';
    }
    cout << '\n';
}

void print_equity_mismatch_line(
    int sample_idx,
    const Hand& p0,
    const Hand& p1,
    const vector<uint8_t>& board_cards,
    uint64_t canon_form_id,
    float pre_v,
    float ref_v
) {
    const Hand hu_hands[2] = {p0, p1};
    const auto canon = CanonicalFormCards::handsAndBoardToCanonical(
        span<const Hand>(hu_hands),
        span<const uint8_t>(board_cards),
        CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT
    );
    const auto flags = cout.flags();
    const auto prec = cout.precision();
    cout << fixed << setprecision(6);
    print_hu_board_line("equity_mismatch[" + to_string(sample_idx) + "]", p0, p1, board_cards);
    print_hu_board_line(
        "  canonical",
        canon.hands[0].hand,
        canon.hands[1].hand,
        canon.community_cards
    );
    cout << "  canonical_id=" << canon_form_id << '\n';
    cout << "  precompute=" << pre_v << " reference=" << ref_v << '\n';
    cout.flags(flags);
    cout.precision(prec);
}

/** Same construction as PlayerEquityStore (anonymous helpers there). */
ompeval::Hand board_from_community_five(const array<uint8_t, 5>& community_cards) {
    ompeval::Hand board(ompeval::Hand::empty());
    for (int i = 0; i < 5; ++i) {
        board += ompeval::Hand(static_cast<unsigned>(community_cards[i]));
    }
    return board;
}

vector<double> showdown_equity_for_runout(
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

vector<double> turn_equity_from_hand_evaluator(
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

        const ompeval::Hand board = board_from_community_five(full_board);
        const vector<double> runout = showdown_equity_for_runout(hands, board, eval);
        for (size_t i = 0; i < hands.size(); ++i) {
            sum[i] += runout[i];
        }
        ++n_rivers;
    }

    if (n_rivers == 0) {
        throw runtime_error("turn_equity_from_hand_evaluator: no valid river cards");
    }
    const double inv = 1.0 / static_cast<double>(n_rivers);
    for (double& s : sum) {
        s *= inv;
    }
    return sum;
}

/** Preflop HU: exact equity via ompeval::EquityCalculator (enumerate all board runouts). */
double preflop_equity_player0_from_equity_calculator(const Hand& h1, const Hand& h2) {
    const vector<Hand> hands{h1, h2};
    vector<ompeval::CardRange> ranges;
    ranges.reserve(hands.size());
    for (const Hand& h : hands) {
        const vector<array<uint8_t, 2>> hv{{h[0], h[1]}};
        ranges.emplace_back(hv);
    }

    constexpr uint64_t board_mask = 0;
    ompeval::EquityCalculator calculator;
    const uint64_t dead_cards = 0;
    const bool enumerate_all = true;
    constexpr double update_interval = 0.2;
    constexpr double stdev_target = 5e-5;
    constexpr unsigned thread_count = 1;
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
        throw runtime_error("EquityCalculator::start failed (preflop reference)");
    }
    calculator.wait();
    return calculator.getResults().equity[0];
}

/** Flop HU: exact equity via ompeval::EquityCalculator (same setup as compute_first_player_equity). */
double flop_equity_player0_from_equity_calculator(
    const Hand& h1,
    const Hand& h2,
    const vector<uint8_t>& board_cards
) {
    if (board_cards.size() != 3) {
        throw invalid_argument("flop_equity_player0_from_equity_calculator: expected 3 community cards");
    }
    const vector<Hand> hands{h1, h2};
    vector<ompeval::CardRange> ranges;
    ranges.reserve(hands.size());
    for (const Hand& h : hands) {
        const vector<array<uint8_t, 2>> hv{{h[0], h[1]}};
        ranges.emplace_back(hv);
    }

    uint64_t board_mask = 0;
    for (uint8_t c : board_cards) {
        board_mask |= ompeval::EquityCalculator::cardIdxToBitMask(c);
    }

    ompeval::EquityCalculator calculator;
    const uint64_t dead_cards = 0;
    const bool enumerate_all = true;
    constexpr double update_interval = 0.2;
    constexpr double stdev_target = 5e-5;
    constexpr unsigned thread_count = 1;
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
        throw runtime_error("EquityCalculator::start failed (flop reference)");
    }
    calculator.wait();
    return calculator.getResults().equity[0];
}

/** Reference equity for player0: preflop/flop via EquityCalculator; turn via HandEvaluator river enumeration. */
double board_equity_player0_ref(const Hand& h1, const Hand& h2, const vector<uint8_t>& board_cards) {
    if (board_cards.empty()) {
        return preflop_equity_player0_from_equity_calculator(h1, h2);
    }
    if (board_cards.size() == 4) {
        const vector<Hand> hands{h1, h2};
        array<uint8_t, 5> community{};
        for (int i = 0; i < 4; ++i) {
            community[static_cast<size_t>(i)] = board_cards[static_cast<size_t>(i)];
        }
        return turn_equity_from_hand_evaluator(hands, community).at(0);
    }
    if (board_cards.size() == 3) {
        return flop_equity_player0_from_equity_calculator(h1, h2, board_cards);
    }
    throw invalid_argument(
        "board_equity_player0_ref: expected 0 (preflop), 3 (flop), or 4 (turn) community cards"
    );
}

using clock_type = chrono::steady_clock;

size_t resident_set_bytes() {
    long rss_pages = 0;
    FILE* fp = fopen("/proc/self/statm", "r");
    if (fp == nullptr) {
        return 0;
    }
    if (fscanf(fp, "%*s%ld", &rss_pages) != 1) {
        rss_pages = 0;
    }
    fclose(fp);
    const long page = sysconf(_SC_PAGESIZE);
    if (page <= 0) {
        return 0;
    }
    return static_cast<size_t>(rss_pages) * static_cast<size_t>(page);
}

double mib_from_bytes(size_t b) {
    return static_cast<double>(b) / (1024.0 * 1024.0);
}

}  // namespace

int main(int argc, char** argv) {
    CLI::App app{
        "Benchmark EquityPrecompute (compute_mph_data --out-dir) vs reference HU equity: preflop/flop via "
        "ompeval::EquityCalculator (enumerate); turn via ompeval::HandEvaluator (enumerate rivers); verify then time"
    };
    string mph_data_dir;
    int n_samples = k_default_n_samples;
    int n_community = 3;
    bool use_f16 = false;
    bool use_u16 = false;
    optional<float> verify_tol_override;
    app.add_option(
             "--mph-data",
             mph_data_dir,
             "Directory with mph.bin and flat_equity_f32.bin / flat_equity_f16.bin / flat_equity_u16.bin"
    )
        ->required();
    app.add_flag(
        "--f16",
        use_f16,
        "Load flat_equity_f16.bin instead of flat_equity_f32.bin (same FLEQTBL1 header + f16 payload)"
    );
    app.add_flag(
        "--u16",
        use_u16,
        "Load flat_equity_u16.bin (FLEQTBL1 + u16 payload); default verify tolerance 1e-4"
    );
    app.add_option(
        "--verify-tol",
        verify_tol_override,
        "Absolute tolerance for precompute vs reference (overrides defaults: f32 1e-5, f16 1e-3, u16 1e-4)"
    );
    app.add_option("-n,--n-samples", n_samples, "CardSampler deals / benchmark size")->capture_default_str()->check(
        CLI::PositiveNumber
    );
    app.add_option(
        "--n-community",
        n_community,
        "Community card count for sampled deals: 0 = preflop, 3 = flop only, 4 = flop+turn (must match precompute)"
    )
        ->capture_default_str()
        ->check(CLI::IsMember({0, 3, 4}));
    CLI11_PARSE(app, argc, argv);

    if (use_f16 && use_u16) {
        cerr << "[benchmark_equity] error: use only one of --f16 and --u16\n";
        return 2;
    }

    const filesystem::path folder{mph_data_dir};
    if (!filesystem::exists(folder) || !filesystem::is_directory(folder)) {
        throw runtime_error("--mph-data is not a directory: " + mph_data_dir);
    }

    const filesystem::path flat_name = use_f16   ? folder / "flat_equity_f16.bin"
        : use_u16                         ? folder / "flat_equity_u16.bin"
                                          : folder / "flat_equity_f32.bin";
    cerr << "[benchmark_equity] loading " << (folder / "mph.bin") << " + " << flat_name.filename() << '\n';
    const auto load_start = clock_type::now();
    optional<EquityPrecomputeF32> pre_f32;
    optional<EquityPrecomputeF16> pre_f16;
    optional<EquityPrecomputeU16> pre_u16;
    if (use_f16) {
        pre_f16.emplace(EquityPrecomputeF16::load(folder));
    } else if (use_u16) {
        pre_u16.emplace(EquityPrecomputeU16::load(folder));
    } else {
        pre_f32.emplace(EquityPrecomputeF32::load(folder));
    }
    const size_t pre_size =
        use_f16 ? pre_f16->size() : use_u16 ? pre_u16->size() : pre_f32->size();
    const auto pre_get = [&](const Hand& h0, const Hand& h1, const vector<uint8_t>& bp) {
        if (use_f16) {
            return pre_f16->getFirstPlayerEquity(h0, h1, bp);
        }
        if (use_u16) {
            return pre_u16->getFirstPlayerEquity(h0, h1, bp);
        }
        return pre_f32->getFirstPlayerEquity(h0, h1, bp);
    };
    cerr << "[benchmark_equity] loaded EquityPrecompute size=" << pre_size << " in "
         << chrono::duration<double>(clock_type::now() - load_start).count() << " s\n";

    const size_t rss_after = resident_set_bytes();
    cerr << "[benchmark_equity] resident RSS after load: " << mib_from_bytes(rss_after)
         << " MiB (/proc/self/statm)\n";
    cerr << "[benchmark_equity] n_community (sample board prefix)=" << n_community << '\n';

    const uint64_t sampler_seed = random_device{}();
    CardSampler sampler(2, sampler_seed);

    struct Sample {
        Hand p0;
        Hand p1;
        vector<uint8_t> board_prefix;
    };
    vector<Sample> samples;
    samples.reserve(static_cast<size_t>(n_samples));

    cerr << "[benchmark_equity] CardSampler deals (" << n_samples << " samples)\n";
    const auto sample_start = clock_type::now();
    for (int q = 0; q < n_samples; ++q) {
        vector<Hand> hands;
        vector<uint8_t> board;
        sampler.sampleCards(hands, board);
        vector<uint8_t> bp(static_cast<size_t>(n_community));
        for (int b = 0; b < n_community; ++b) {
            bp[static_cast<size_t>(b)] = board[static_cast<size_t>(b)];
        }
        samples.push_back({hands[0], hands[1], std::move(bp)});
    }
    cerr << "[benchmark_equity] sampling done (" << chrono::duration<double>(clock_type::now() - sample_start).count()
         << " s)\n";

    const float default_tol = use_f16 ? k_tol_f16 : use_u16 ? k_tol_u16 : k_tol;
    const float verify_tol = verify_tol_override.value_or(default_tol);
    cerr << "[benchmark_equity] verify: comparing precompute vs reference equity (tol=" << verify_tol << ")\n";
    int verify_bad = 0;
    struct WrongSample {
        int idx;
        uint64_t canon_id;
        float pre_v;
        float ref_v;
    };
    vector<WrongSample> wrong_samples;
    wrong_samples.reserve(static_cast<size_t>(k_max_verify_reports));
    uint64_t first_bad_cid = 0;
    float first_pre = 0.f, first_ref = 0.f;
    const auto verify_start = clock_type::now();
    for (int q = 0; q < n_samples; ++q) {
        const Sample& s = samples[static_cast<size_t>(q)];
        const uint64_t cid = canonical_board_packed_id(s.p0, s.p1, s.board_prefix);
        const float pre_v = pre_get(s.p0, s.p1, s.board_prefix);
        const float ref_v = static_cast<float>(board_equity_player0_ref(s.p0, s.p1, s.board_prefix));
        if (fabs(static_cast<double>(pre_v - ref_v)) > static_cast<double>(verify_tol)) {
            if (verify_bad == 0) {
                first_bad_cid = cid;
                first_pre = pre_v;
                first_ref = ref_v;
            }
            ++verify_bad;
            if (static_cast<int>(wrong_samples.size()) < k_max_verify_reports) {
                wrong_samples.push_back({q, cid, pre_v, ref_v});
            }
        }
    }
    cerr << "[benchmark_equity] verify finished (" << chrono::duration<double>(clock_type::now() - verify_start).count()
         << " s) mismatches=" << verify_bad << '/' << n_samples << '\n';
    if (verify_bad != 0) {
        cerr << "[benchmark_equity] first mismatch canon_id=" << first_bad_cid << " precompute=" << first_pre
             << " reference=" << first_ref << '\n';
        cerr << "[benchmark_equity] NOTE: mismatches are expected for random deals if those situations are not "
                "in the precompute key set.\n";

        cout << "\n=== benchmark_equity: precompute vs reference mismatch ===\n";
        cout << "total=" << verify_bad << '\n';
        for (const WrongSample& w : wrong_samples) {
            const Sample& s = samples[static_cast<size_t>(w.idx)];
            print_equity_mismatch_line(w.idx, s.p0, s.p1, s.board_prefix, w.canon_id, w.pre_v, w.ref_v);
        }
        if (verify_bad > static_cast<int>(wrong_samples.size())) {
            cout << "... (" << (verify_bad - static_cast<int>(wrong_samples.size()))
                 << " more not shown; cap=" << k_max_verify_reports << ")\n";
        }
        cout << '\n';
    }

    volatile float sink = 0;
    auto bench_precompute = [&] {
        const auto t0 = clock_type::now();
        for (int q = 0; q < n_samples; ++q) {
            const Sample& s = samples[static_cast<size_t>(q)];
            sink += pre_get(s.p0, s.p1, s.board_prefix);
        }
        return chrono::duration<double>(clock_type::now() - t0).count();
    };
    auto bench_ref_equity = [&] {
        const auto t0 = clock_type::now();
        for (int q = 0; q < n_samples; ++q) {
            const Sample& s = samples[static_cast<size_t>(q)];
            sink += static_cast<float>(board_equity_player0_ref(s.p0, s.p1, s.board_prefix));
        }
        return chrono::duration<double>(clock_type::now() - t0).count();
    };

    cerr << "[benchmark_equity] timing (" << n_samples << " queries)\n";
    const auto bench_phase_start = clock_type::now();
    const double t_pre = bench_precompute();
    const double t_ref = bench_ref_equity();
    cerr << "[benchmark_equity] timing phase " << chrono::duration<double>(clock_type::now() - bench_phase_start).count()
         << " s total\n";

    auto qps = [](int n, double secs) {
        return secs > 0.0 ? static_cast<double>(n) / secs : 0.0;
    };
    const char* ref_label =
        n_community == 4 ? "reference HandEvaluator (enumerate rivers)"
        : n_community == 0 ? "reference EquityCalculator (preflop enumerate)"
                           : "reference EquityCalculator (enumerate turn+river)";
    const char* flat_label = use_f16 ? " f16" : use_u16 ? " u16" : " f32";
    cerr << "  EquityPrecompute (mph+flat" << flat_label << "): " << t_pre << " s ("
         << qps(n_samples, t_pre) << " q/s)\n";
    cerr << "  " << ref_label << ": " << t_ref << " s (" << qps(n_samples, t_ref) << " q/s)\n";
    cerr << "  (sink " << sink << " — ignore)\n";

    return verify_bad != 0 ? 1 : 0;
}
