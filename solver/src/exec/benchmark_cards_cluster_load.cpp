/**
 * Compare load time: CardsClusterMap::readStageCardsMap (single-threaded sequential read)
 * vs readStageCardsMapMP (parallel segments + merge).
 *
 * Usage:
 *   benchmark_cards_cluster_load_solver_exec <cluster_file.bin> [--repeat N] [--no-warmup]
 * Example:
 *   benchmark_cards_cluster_load_solver_exec data/clusters/flop_clusters.bin --repeat 5
 */

#include "solver/infoset_data/cards_cluster.h"

#include <CLI/CLI.hpp>

#include <chrono>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <string>

using namespace std;
namespace fs = filesystem;
using clk = chrono::steady_clock;

static size_t entrySizeForNCards(size_t n_cards) {
    return n_cards + 4;
}

/** Infer 5 / 6 / 7 from file size (same layout as cluster binaries). */
static size_t detectNCards(const fs::path& path) {
    const uintmax_t sz = fs::file_size(path);
    for (size_t n : {5u, 6u, 7u}) {
        const size_t es = entrySizeForNCards(n);
        if (sz % es == 0) {
            return n;
        }
    }
    throw runtime_error(
        "Could not infer card count from file size " + to_string(sz) +
        " (expected flop=5, turn=6, or river=7 card keys per entry)"
    );
}

template <size_t n_cards>
static void runBenchmark(const fs::path& file, int repeat, bool warmup) {
    using Map = CardsToIntMap<n_cards>;

    auto run_st = [&]() { return CardsClusterMap::readStageCardsMap<n_cards>(file); };
    auto run_mp = [&]() { return CardsClusterMap::readStageCardsMapMP<n_cards>(file); };

    if (warmup) {
        Map w1 = run_st();
        Map w2 = run_mp();
        (void)w1;
        (void)w2;
    }

    double sum_st = 0;
    double sum_mp = 0;
    size_t entries = 0;

    for (int i = 0; i < repeat; ++i) {
        auto t0 = clk::now();
        Map m_st = run_st();
        auto t1 = clk::now();
        sum_st += chrono::duration<double>(t1 - t0).count();
        entries = m_st.size();

        auto t2 = clk::now();
        Map m_mp = run_mp();
        auto t3 = clk::now();
        sum_mp += chrono::duration<double>(t3 - t2).count();

        if (m_st.size() != m_mp.size()) {
            cerr << "warning: size mismatch ST=" << m_st.size() << " MP=" << m_mp.size() << "\n";
        }
    }

    const double avg_st = sum_st / repeat;
    const double avg_mp = sum_mp / repeat;
    const double speedup = avg_mp > 0 ? (avg_st / avg_mp) : 0;

    const uintmax_t file_bytes = fs::file_size(file);

    cout << fixed << setprecision(6);
    cout << "file: " << file << "\n";
    cout << "n_cards (key width): " << n_cards << "\n";
    cout << "file_size_bytes: " << file_bytes << "\n";
    cout << "entries: " << entries << "\n";
    cout << "repeat: " << repeat << " warmup: " << (warmup ? "yes" : "no") << "\n";
    cout << "readStageCardsMap (ST) avg_s: " << avg_st << "\n";
    cout << "readStageCardsMapMP (MP) avg_s: " << avg_mp << "\n";
    // ratio time(ST)/time(MP); >1 means MP wall clock is faster
    cout << "time(ST)/time(MP): " << speedup << "  (MP faster when > 1)\n";
}

static void dispatch(const fs::path& file, int repeat, bool warmup) {
    const size_t n = detectNCards(file);
    if (n == 5) {
        runBenchmark<5>(file, repeat, warmup);
    } else if (n == 6) {
        runBenchmark<6>(file, repeat, warmup);
    } else if (n == 7) {
        runBenchmark<7>(file, repeat, warmup);
    } else {
        throw logic_error("detectNCards returned unexpected value");
    }
}

int main(int argc, char** argv) {
    fs::path path;
    int repeat = 3;
    bool no_warmup = false;

    CLI::App app{"Benchmark cluster map load: ST vs MP"};
    app.add_option("file", path, "Path to flop_clusters.bin, turn_clusters.bin, or river_clusters.bin")
        ->required();
    app.add_option("-r,--repeat", repeat, "Timed iterations (each runs both ST and MP once)")
        ->check(CLI::PositiveNumber)
        ->default_val(1);
    app.add_flag("--no-warmup", no_warmup, "Skip one warmup load of each mode");

    CLI11_PARSE(app, argc, argv);

    const bool warmup = !no_warmup;

    if (!fs::exists(path)) {
        cerr << "File not found: " << path << "\n";
        return 1;
    }
    if (!fs::is_regular_file(path)) {
        cerr << "Not a regular file: " << path << "\n";
        return 1;
    }

    try {
        dispatch(path, repeat, warmup);
    } catch (const exception& e) {
        cerr << "Error: " << e.what() << "\n";
        return 1;
    }
    return 0;
}
