#include "hand_data/card.h"
#include "hand_data/hand.h"
#include "round_view/canonical_form_cards.h"
#include "solver/round_cards/card_sampler.h"

#include <CLI/CLI.hpp>

#include "include/pthash.hpp"

#include <essentials.hpp>

#include <ompeval/EquityCalculator.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <functional>
#include <optional>
#include <random>
#include <stdexcept>
#include <utility>
#include <unordered_map>
#include <vector>

#include <unistd.h>

#include <gtl/phmap.hpp>

using namespace std;

namespace {

// Row id matches compute_flops (full canonical getCardsFormId).
constexpr array<char, 8> k_map_magic{{'F', 'L', 'E', 'Q', 'M', 'A', 'P', '3'}};
constexpr array<char, 8> k_flat_equity_magic{{'F', 'L', 'E', 'Q', 'T', 'B', 'L', '1'}};
constexpr int k_default_n_samples = 100'000;
constexpr int k_max_map_miss_reports = 10;
constexpr float k_tol = 5e-5f;

struct murmur_u128_key {
    typedef pthash::hash128 hash_type;
    static hash_type hash(uint64_t const& id, uint64_t seed) {
        return pthash::murmurhash2_128::hash(id, seed);
    }
};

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

uint64_t canonical_flop_packed_id(const Hand& p0, const Hand& p1, const array<uint8_t, 3>& flop) {
    const vector<uint8_t> flop_vec{flop[0], flop[1], flop[2]};
    const auto canon = CanonicalFormCards::handsAndBoardToCanonical({p0, p1}, flop_vec);
    array<uint8_t, 7> packed{};
    packed[0] = canon.hands[0].hand[0];
    packed[1] = canon.hands[0].hand[1];
    packed[2] = canon.hands[1].hand[0];
    packed[3] = canon.hands[1].hand[1];
    packed[4] = canon.community_cards[0];
    packed[5] = canon.community_cards[1];
    packed[6] = canon.community_cards[2];
    return CanonicalFormCards::getCardsFormId(packed.data(), packed.size());
}

void print_map_miss_details(int sample_idx, const Hand& p0, const Hand& p1, const array<uint8_t, 3>& flop) {
    const vector<uint8_t> flop_vec{flop[0], flop[1], flop[2]};
    const auto canon = CanonicalFormCards::handsAndBoardToCanonical({p0, p1}, flop_vec);
    array<uint8_t, 7> packed{};
    packed[0] = canon.hands[0].hand[0];
    packed[1] = canon.hands[0].hand[1];
    packed[2] = canon.hands[1].hand[0];
    packed[3] = canon.hands[1].hand[1];
    packed[4] = canon.community_cards[0];
    packed[5] = canon.community_cards[1];
    packed[6] = canon.community_cards[2];
    const uint64_t canon_form_id = CanonicalFormCards::getCardsFormId(packed.data(), packed.size());

    cout << "map_miss[" << sample_idx << "] sample: p0=" << Card::cardIndexToString(p0[0]) << ' '
         << Card::cardIndexToString(p0[1]) << " (" << static_cast<int>(p0[0]) << ','
         << static_cast<int>(p0[1]) << ") p1=" << Card::cardIndexToString(p1[0]) << ' '
         << Card::cardIndexToString(p1[1]) << " (" << static_cast<int>(p1[0]) << ','
         << static_cast<int>(p1[1]) << ") flop=" << Card::cardIndexToString(flop[0]) << ' '
         << Card::cardIndexToString(flop[1]) << ' ' << Card::cardIndexToString(flop[2]) << " ("
         << static_cast<int>(flop[0]) << ',' << static_cast<int>(flop[1]) << ','
         << static_cast<int>(flop[2]) << ")\n";
    cout << "map_miss[" << sample_idx << "] canonical cards: h0=" << Card::cardIndexToString(packed[0])
         << ' ' << Card::cardIndexToString(packed[1]) << " h1=" << Card::cardIndexToString(packed[2])
         << ' ' << Card::cardIndexToString(packed[3]) << " board=" << Card::cardIndexToString(packed[4])
         << ' ' << Card::cardIndexToString(packed[5]) << ' ' << Card::cardIndexToString(packed[6]) << '\n';
    cout << "map_miss[" << sample_idx << "] canonical ints: " << static_cast<int>(packed[0]);
    for (size_t i = 1; i < packed.size(); ++i) {
        cout << ' ' << static_cast<int>(packed[i]);
    }
    cout << '\n';
    cout << "map_miss[" << sample_idx << "] canonical id: " << canon_form_id << '\n';
}

double flop_equity_player0(const Hand& h1, const Hand& h2, const array<uint8_t, 3>& flop) {
    const vector<array<uint8_t, 2>> c0{{h1[0], h1[1]}};
    const vector<array<uint8_t, 2>> c1{{h2[0], h2[1]}};
    const vector<ompeval::CardRange> ranges{
        ompeval::CardRange(c0),
        ompeval::CardRange(c1),
    };

    uint64_t board_mask = 0;
    for (uint8_t fc : flop) {
        board_mask |= ompeval::EquityCalculator::cardIdxToBitMask(fc);
    }

    ompeval::EquityCalculator calculator;
    const uint64_t dead_cards = 0;
    const bool enumerate_all = true;
    const double update_interval = 0.2;
    const double stdev_target = 5e-5;
    const unsigned thread_count = 1;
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

optional<float> lookup_equity_hero_mph_if_in_map(
    const Hand& hero,
    const Hand& villain,
    const vector<uint8_t>& flop3,
    const pthash::single_phf<murmur_u128_key, pthash::dictionary_dictionary, true>& mph,
    const vector<float>& table,
    const unordered_map<uint64_t, float>& by_id
) {
    auto canon = CanonicalFormCards::handsAndBoardToCanonical({hero, villain}, flop3);
    array<uint8_t, 7> packed{};
    packed[0] = canon.hands[0].hand[0];
    packed[1] = canon.hands[0].hand[1];
    packed[2] = canon.hands[1].hand[0];
    packed[3] = canon.hands[1].hand[1];
    packed[4] = canon.community_cards[0];
    packed[5] = canon.community_cards[1];
    packed[6] = canon.community_cards[2];
    const uint64_t id = CanonicalFormCards::getCardsFormId(packed.data(), packed.size());
    if (by_id.find(id) == by_id.end()) {
        return nullopt;
    }
    const size_t idx = static_cast<size_t>(mph(id));
    float v = table.at(idx);
    if (canon.hands[0].original_index != 0) {
        v = 1.f - v;
    }
    return v;
}

using clock_type = chrono::steady_clock;
using FlatIdMap = gtl::flat_hash_map<uint64_t, float>;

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

template <typename Map>
optional<float> lookup_equity_for_hero_if_in_map(
    const Hand& hero,
    const Hand& villain,
    const vector<uint8_t>& flop3,
    Map const& m
) {
    auto canon = CanonicalFormCards::handsAndBoardToCanonical({hero, villain}, flop3);
    array<uint8_t, 7> packed{};
    packed[0] = canon.hands[0].hand[0];
    packed[1] = canon.hands[0].hand[1];
    packed[2] = canon.hands[1].hand[0];
    packed[3] = canon.hands[1].hand[1];
    packed[4] = canon.community_cards[0];
    packed[5] = canon.community_cards[1];
    packed[6] = canon.community_cards[2];
    const uint64_t id = CanonicalFormCards::getCardsFormId(packed.data(), packed.size());
    const auto it = m.find(id);
    if (it == m.end()) {
        return nullopt;
    }
    float v = it->second;
    if (canon.hands[0].original_index != 0) {
        v = 1.f - v;
    }
    return v;
}

}  // namespace

int main(int argc, char** argv) {
    CLI::App app{
        "Benchmark flop equity map (FLEQMAP3): std::unordered_map vs gtl::flat_hash_map vs PTHash+vector vs ompeval"
    };
    string map_path;
    optional<string> mph_in_path;
    optional<string> mph_out_path;
    optional<string> flat_out_path;
    int n_samples = k_default_n_samples;
    app.add_option("map", map_path, "flop_equity_map.bin (FLEQMAP3 from compute_flops)")->required();
    app.add_option("-n,--n-samples", n_samples, "CardSampler deals / lookup benchmark size")->capture_default_str()->check(
        CLI::PositiveNumber
    );
    app.add_option(
        "--mph-in",
        mph_in_path,
        "Load PTHash MPH (essentials::save format; same key set as map); skips build"
    );
    app.add_option(
        "--mph-out",
        mph_out_path,
        "Write PTHash MPH via essentials::save (after --mph-in load or after build; same binary format)"
    );
    app.add_option(
        "--flat-out",
        flat_out_path,
        "Write FLEQTBL1: magic + u64le count + count×f32le equities (MPH table order; index i = mph(id))"
    );
    CLI11_PARSE(app, argc, argv);

    ifstream in(map_path, ios::binary);
    if (!in) {
        throw runtime_error("cannot open: " + map_path);
    }
    array<char, 8> magic{};
    in.read(magic.data(), static_cast<streamsize>(magic.size()));
    if (!in || magic != k_map_magic) {
        throw runtime_error("bad magic (expected FLEQMAP3; re-run compute_flops on 2PFCANv3)");
    }
    const uint64_t n_rows = read_u64_le(in);
    if (!in) {
        throw runtime_error("read n_rows failed");
    }
    cerr << "[benchmark_flops] map file: " << map_path << '\n';
    cerr << "[benchmark_flops] rows in file (header n): " << n_rows << '\n';
    cerr << "[benchmark_flops] begin loading " << n_rows << " records from disk\n";

    const auto load_start = clock_type::now();
    unordered_map<uint64_t, float> by_id;
    by_id.reserve(static_cast<size_t>(min<uint64_t>(n_rows, numeric_limits<size_t>::max() / 2)));

    for (uint64_t i = 0; i < n_rows; ++i) {
        const uint64_t id = read_u64_le(in);
        const float eq = read_f32_le(in);
        const auto [it, inserted] = by_id.emplace(id, eq);
        if (!inserted) {
            if (fabs(it->second - eq) > k_tol) {
                throw runtime_error("duplicate id with inconsistent equity");
            }
        }
    }
    if (!in || in.peek() != EOF) {
        throw runtime_error("trailing garbage or short file");
    }

    cerr << "[benchmark_flops] end loading ("
         << chrono::duration<double>(clock_type::now() - load_start).count() << " s)\n";

    const uint64_t n_keys = by_id.size();
    if (n_keys != n_rows) {
        cerr << "[benchmark_flops] note: " << (n_rows - n_keys) << " duplicate id rows merged\n";
    }

    const size_t rss_after_std_umap = resident_set_bytes();
    cerr << "[benchmark_flops] resident RSS after std::unordered_map load: " << mib_from_bytes(rss_after_std_umap)
         << " MiB (/proc/self/statm)\n";

    FlatIdMap by_flat;
    by_flat.reserve(static_cast<size_t>(n_keys));
    for (const auto& e : by_id) {
        by_flat.emplace(e.first, e.second);
    }
    const size_t rss_after_flat_dup = resident_set_bytes();
    cerr << "[benchmark_flops] resident RSS after +gtl::flat_hash_map (duplicate of map entries): "
         << mib_from_bytes(rss_after_flat_dup) << " MiB";
    if (rss_after_std_umap > 0 && rss_after_flat_dup >= rss_after_std_umap) {
        cerr << " (+" << mib_from_bytes(rss_after_flat_dup - rss_after_std_umap) << " MiB vs umap-only)";
    }
    cerr << '\n';

    pthash::single_phf<murmur_u128_key, pthash::dictionary_dictionary, true> mph;
    const auto mph_start = clock_type::now();

    if (mph_in_path) {
        cerr << "[benchmark_flops] loading PTHash MPH from " << *mph_in_path << " (" << n_keys
             << " map keys)\n";
        essentials::load(mph, mph_in_path->c_str());
        if (mph.num_keys() != n_keys) {
            throw runtime_error(
                "loaded MPH num_keys (" + to_string(mph.num_keys()) + ") != map unique keys (" +
                to_string(n_keys) + "); rebuild or use matching map/MPH pair"
            );
        }
    } else {
        vector<uint64_t> keys;
        keys.reserve(static_cast<size_t>(n_keys));
        for (const auto& [k, _] : by_id) {
            keys.push_back(k);
        }

        pthash::build_configuration config;
        config.c = 6.0;
        config.alpha = 0.94;
        config.minimal_output = true;
        config.verbose_output = false;

        cerr << "[benchmark_flops] begin PTHash MPHF build (" << n_keys << " keys)\n";
        mph.build_in_internal_memory(keys.begin(), keys.size(), config);
    }

    if (mph_out_path) {
        const filesystem::path out_mph{*mph_out_path};
        if (out_mph.has_parent_path()) {
            filesystem::create_directories(out_mph.parent_path());
        }
        cerr << "[benchmark_flops] writing PTHash MPH to " << *mph_out_path << '\n';
        essentials::save(mph, mph_out_path->c_str());
    }

    cerr << "[benchmark_flops] begin filling equity table\n";

    vector<pair<uint64_t, float>> kv;
    kv.reserve(static_cast<size_t>(n_keys));
    for (const auto& entry : by_id) {
        kv.push_back(entry);
    }

    vector<float> table(mph.num_keys());
    #pragma omp parallel for schedule(static)
    for (ptrdiff_t i = 0; i < static_cast<ptrdiff_t>(n_keys); ++i) {
        const uint64_t id = kv[static_cast<size_t>(i)].first;
        const float eq = kv[static_cast<size_t>(i)].second;
        const size_t idx = static_cast<size_t>(mph(id));
        table.at(idx) = eq;
    }

    int bad_fill = 0;
    #pragma omp parallel for schedule(static) reduction(+ : bad_fill)
    for (ptrdiff_t i = 0; i < static_cast<ptrdiff_t>(n_keys); ++i) {
        const uint64_t id = kv[static_cast<size_t>(i)].first;
        const float eq = kv[static_cast<size_t>(i)].second;
        const size_t idx = static_cast<size_t>(mph(id));
        if (fabs(table.at(idx) - eq) > k_tol) {
            ++bad_fill;
        }
    }
    if (bad_fill != 0) {
        throw runtime_error("MPH table fill check failed");
    }

    if (flat_out_path) {
        const filesystem::path out_flat{*flat_out_path};
        if (out_flat.has_parent_path()) {
            filesystem::create_directories(out_flat.parent_path());
        }
        ofstream out(*flat_out_path, ios::binary);
        if (!out) {
            throw runtime_error("cannot open --flat-out: " + *flat_out_path);
        }
        out.write(k_flat_equity_magic.data(), static_cast<streamsize>(k_flat_equity_magic.size()));
        write_u64_le(out, static_cast<uint64_t>(table.size()));
        for (float v : table) {
            write_f32_le(out, v);
        }
        out.flush();
        if (!out) {
            throw runtime_error("write failed: " + *flat_out_path);
        }
        cerr << "[benchmark_flops] wrote FLEQTBL1 flat equity vector (" << table.size()
             << " f32, same order as PTHash cells) to " << *flat_out_path << '\n';
    }

    cerr << "[benchmark_flops] end PTHash MPH load/build and equity table fill ("
         << chrono::duration<double>(clock_type::now() - mph_start).count() << " s)\n";
    cerr << "[benchmark_flops] MPH bits/key "
         << (static_cast<double>(mph.num_bits()) / static_cast<double>(mph.num_keys())) << '\n';

    const size_t rss_after_mph_table_kv = resident_set_bytes();
    cerr << "[benchmark_flops] resident RSS after +PTHash + vector<float> table + kv[]: "
         << mib_from_bytes(rss_after_mph_table_kv) << " MiB";
    if (rss_after_flat_dup > 0 && rss_after_mph_table_kv >= rss_after_flat_dup) {
        cerr << " (+" << mib_from_bytes(rss_after_mph_table_kv - rss_after_flat_dup) << " MiB vs prev)";
    }
    cerr << '\n';
    {
        const double mph_blob_mib = mib_from_bytes((mph.num_bits() + 7) / 8);
        const double table_mib = mib_from_bytes(table.size() * sizeof(float));
        const double kv_mib = mib_from_bytes(kv.size() * sizeof(decltype(kv)::value_type));
        cerr << "[benchmark_flops] component size hints (not RSS): MPH ~" << mph_blob_mib
             << " MiB (num_bits), table " << table_mib << " MiB, kv " << kv_mib
             << " MiB — all three coexist below; pick one structure in production\n";
    }

    const uint64_t sampler_seed = random_device{}();
    CardSampler sampler(2, sampler_seed);

    struct Sample {
        Hand p0;
        Hand p1;
        array<uint8_t, 3> flop;
    };
    vector<Sample> samples;
    samples.reserve(static_cast<size_t>(n_samples));

    cerr << "[benchmark_flops] begin CardSampler deals (" << n_samples << " samples)\n";
    const auto sample_start = clock_type::now();
    for (int q = 0; q < n_samples; ++q) {
        vector<Hand> hands;
        array<uint8_t, 5> board{};
        sampler.sampleRoundCards(hands, board);
        const array<uint8_t, 3> flop{board[0], board[1], board[2]};
        samples.push_back({hands[0], hands[1], flop});
    }
    cerr << "[benchmark_flops] end CardSampler deals ("
         << chrono::duration<double>(clock_type::now() - sample_start).count() << " s)\n";

    cerr << "[benchmark_flops] begin correctness verification (" << n_samples
         << " samples vs ompeval; missing ids are normal)\n";
    const auto verify_start = clock_type::now();
    int bad = 0;
    uint64_t map_hits = 0;
    int map_miss_reports = 0;
    uint64_t map_misses_total = 0;
    uint64_t first_bad_cid = 0;
    float first_truth = 0.f, first_u = 0.f, first_f = 0.f, first_m = 0.f;
    for (int q = 0; q < n_samples; ++q) {
        if (q > 0 && q % 10'000 == 0) {
            cerr << "[benchmark_flops] correctness progress " << q << '/' << n_samples
                 << " map_hits=" << map_hits << '\n';
        }
        const Sample& s = samples[static_cast<size_t>(q)];
        const float truth =
            static_cast<float>(flop_equity_player0(s.p0, s.p1, s.flop));

        const vector<uint8_t> flop_vec{s.flop[0], s.flop[1], s.flop[2]};
        const auto u_l = lookup_equity_for_hero_if_in_map(s.p0, s.p1, flop_vec, by_id);
        const auto f_l = lookup_equity_for_hero_if_in_map(s.p0, s.p1, flop_vec, by_flat);
        const auto m_l =
            lookup_equity_hero_mph_if_in_map(s.p0, s.p1, flop_vec, mph, table, by_id);

        if (u_l.has_value() != f_l.has_value() || u_l.has_value() != m_l.has_value()) {
            throw runtime_error("map vs flat_hash_map vs MPH in-map mismatch for same hero/villain");
        }
        if (!u_l.has_value()) {
            ++map_misses_total;
            if (map_miss_reports < k_max_map_miss_reports) {
                print_map_miss_details(q, s.p0, s.p1, s.flop);
                ++map_miss_reports;
            }
            continue;
        }
        ++map_hits;
        if (fabs(*u_l - truth) > k_tol || fabs(*f_l - truth) > k_tol || fabs(*m_l - truth) > k_tol ||
            fabs(*u_l - *f_l) > k_tol || fabs(*u_l - *m_l) > k_tol) {
            if (bad == 0) {
                first_bad_cid = canonical_flop_packed_id(s.p0, s.p1, s.flop);
                first_truth = truth;
                first_u = *u_l;
                first_f = *f_l;
                first_m = *m_l;
            }
            ++bad;
        }
    }
    cerr << "[benchmark_flops] end correctness verification ("
         << chrono::duration<double>(clock_type::now() - verify_start).count()
         << " s) map_hits=" << map_hits << '/' << n_samples << " map_misses=" << map_misses_total << '\n';
    if (map_misses_total > static_cast<uint64_t>(k_max_map_miss_reports)) {
        cerr << "[benchmark_flops] map miss details: printed first " << k_max_map_miss_reports << " of "
             << map_misses_total << " misses (see stdout)\n";
    }
    if (map_hits == 0) {
        cerr << "[benchmark_flops] WARNING: no sampled deals hit map keys; map checks skipped\n";
    }
    if (bad != 0) {
        cerr << "[benchmark_flops] FAILED: " << bad << " / " << map_hits << " in-map mismatches\n";
        cerr << "[benchmark_flops] first mismatch canon_id=" << first_bad_cid
             << " ompeval=" << first_truth
             << " unordered_map=" << first_u << " flat_hash_map=" << first_f << " mph=" << first_m
             << " tol=" << k_tol << '\n';
        return 1;
    }
    cerr << "[benchmark_flops] all in-map checks passed (" << map_hits << " comparisons)\n";

    volatile float sink = 0;
    auto bench_hash = [&] {
        const auto t0 = clock_type::now();
        for (int q = 0; q < n_samples; ++q) {
            const Sample& s = samples[static_cast<size_t>(q)];
            const vector<uint8_t> flop_vec{s.flop[0], s.flop[1], s.flop[2]};
            if (const auto v = lookup_equity_for_hero_if_in_map(s.p0, s.p1, flop_vec, by_id)) {
                sink += *v;
            }
        }
        return chrono::duration<double>(clock_type::now() - t0).count();
    };
    auto bench_flat = [&] {
        const auto t0 = clock_type::now();
        for (int q = 0; q < n_samples; ++q) {
            const Sample& s = samples[static_cast<size_t>(q)];
            const vector<uint8_t> flop_vec{s.flop[0], s.flop[1], s.flop[2]};
            if (const auto v = lookup_equity_for_hero_if_in_map(s.p0, s.p1, flop_vec, by_flat)) {
                sink += *v;
            }
        }
        return chrono::duration<double>(clock_type::now() - t0).count();
    };
    auto bench_mph = [&] {
        const auto t0 = clock_type::now();
        for (int q = 0; q < n_samples; ++q) {
            const Sample& s = samples[static_cast<size_t>(q)];
            const vector<uint8_t> flop_vec{s.flop[0], s.flop[1], s.flop[2]};
            if (const auto v =
                    lookup_equity_hero_mph_if_in_map(s.p0, s.p1, flop_vec, mph, table, by_id)) {
                sink += *v;
            }
        }
        return chrono::duration<double>(clock_type::now() - t0).count();
    };
    auto bench_omp = [&] {
        const auto t0 = clock_type::now();
        for (int q = 0; q < n_samples; ++q) {
            const Sample& s = samples[static_cast<size_t>(q)];
            sink += static_cast<float>(flop_equity_player0(s.p0, s.p1, s.flop));
        }
        return chrono::duration<double>(clock_type::now() - t0).count();
    };

    cerr << "[benchmark_flops] begin timing benchmarks (4 × " << n_samples << " lookups + ompeval)\n";
    const auto bench_phase_start = clock_type::now();
    const double t_hash = bench_hash();
    const double t_flat = bench_flat();
    const double t_mph = bench_mph();
    const double t_omp = bench_omp();
    cerr << "[benchmark_flops] end timing benchmarks ("
         << chrono::duration<double>(clock_type::now() - bench_phase_start).count() << " s total)\n";

    auto qps = [](int n, double secs) {
        return secs > 0.0 ? static_cast<double>(n) / secs : 0.0;
    };
    cerr << "[benchmark_flops] timing " << n_samples << " queries:\n";
    cerr << "  unordered_map lookup: " << t_hash << " s (" << qps(n_samples, t_hash) << " q/s)\n";
    cerr << "  gtl::flat_hash_map:    " << t_flat << " s (" << qps(n_samples, t_flat) << " q/s)\n";
    cerr << "  PTHash + flat vector: " << t_mph << " s (" << qps(n_samples, t_mph) << " q/s)\n";
    cerr << "  ompeval enumerate:    " << t_omp << " s (" << qps(n_samples, t_omp) << " q/s)\n";
    cerr << "  (sink " << sink << " — ignore)\n";

    return 0;
}
