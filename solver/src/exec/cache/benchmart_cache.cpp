// Benchmark old vs new card caches on postflop parallel MCCFR training.
//
// Usage:
//   cache_benchmart_cache_solver_exec -c CLUSTERS --flop As6h7c [-n ITERS] [--mp]
//       [--equity-data DIR] [--no-turn-eq] [--stack BB]

#include "solver/exec/bet_rules.h"
#include "solver/exec/postflop_deal_ranges.h"
#include "solver/game_node/action_id_as_chips_rules.h"
#include "solver/game_node/round_node.h"
#include "solver/hollow_node/hollow_tree_builder.h"
#include "solver/mccfr/bucketed_cfr_data.h"
#include "solver/mccfr/parallel_mccfr.h"
#include "solver/misc_utils/log_utils.h"
#include "solver/mixed_cards_node/range_cards_data.h"
#include "solver/round_cards/canonical_cards_cache.h"
#include "solver/round_cards/cards_key_cache_canon.h"
#include "solver/round_cards/equity_cache.h"
#include "solver/round_cards/equity_calc.h"
#include "solver/round_cards/hand_range.h"
#include "solver/serialization/game_info.h"
#include "hand_data/card.h"
#include "hand_data/stage.h"

#include <CLI/CLI.hpp>

#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace std;
using namespace mixed_cards;
using namespace hollow_mccfr;

namespace {

using Clock = chrono::steady_clock;

struct CliOpts {
    string clusters_dir;
    vector<string> flop;
    int n_iterations = 100000;
    double starting_stack_bb = 20.0;
    optional<string> equity_data_dir;
    bool no_turn_eq = false;
    bool mp = true;
};

struct BenchResult {
    double precompute_canon_sec = 0.0;
    double precompute_equity_sec = 0.0;
    double train_sec = 0.0;
    size_t num_infosets = 0;
};

array<uint8_t, 3> parseFlopCards(vector<string> flop) {
    if (flop.size() != 1 && flop.size() != 3) {
        throw runtime_error("cache benchmark: expected 1 or 3 flop card strings");
    }

    if (flop.size() == 1) {
        string flop_str = flop[0];
        vector<string> cards;
        if (flop_str.size() == 6) {
            cards = {
                flop_str.substr(0, 2),
                flop_str.substr(2, 2),
                flop_str.substr(4, 2)
            };
        } else {
            stringstream ss(flop_str);
            string card;
            while (getline(ss, card, ',')) {
                cards.push_back(card);
            }
        }
        return parseFlopCards(cards);
    }

    array<uint8_t, 3> flop_cards;
    for (int i = 0; i < 3; ++i) {
        flop_cards[i] = Card::cardStringToIndex(flop[i]);
    }
    return flop_cards;
}

string formatFlop(array<uint8_t, 3> flop) {
    return Card::cardIndexToString(flop[0]) + " "
         + Card::cardIndexToString(flop[1]) + " "
         + Card::cardIndexToString(flop[2]);
}

BenchResult runOldPath(
    shared_ptr<HollowActionNode> hollow_root,
    const vector<optional<HandRange>>& deal_ranges,
    array<uint8_t, 3> flop_cards,
    shared_ptr<const CardsClusterMap> cluster_map,
    int n_iterations,
    bool mp
) {
    vector<uint8_t> flop_vec{flop_cards[0], flop_cards[1], flop_cards[2]};

    ActionKeyRegistry key_registry = ActionKeyRegistry::traverseTreeAssignIds(*hollow_root);
    auto cards_registry = make_shared<const CardsKeyRegistry>(
        CardsKeyRegistry::buildRegistry(
            deal_ranges,
            make_shared<CardsClusterKeyMap>(cluster_map),
            flop_vec
        )
    );
    auto cfr_store = make_shared<BucketedCFRData>(key_registry, *cards_registry);
    ParallelHollowMCCFR parallel_mccfr(
        hollow_root,
        cfr_store,
        deal_ranges,
        flop_vec,
        cards_registry,
        make_shared<TwoPlayerEquityMap>()
    );

    const auto t0 = Clock::now();
    parallel_mccfr.run(static_cast<size_t>(n_iterations), /*batch_size=*/1, mp);
    const auto t1 = Clock::now();

    BenchResult result;
    result.train_sec = chrono::duration<double>(t1 - t0).count();
    result.num_infosets = cfr_store->numInfosets();
    return result;
}

BenchResult runNewPath(
    shared_ptr<HollowActionNode> hollow_root,
    const vector<optional<HandRange>>& deal_ranges,
    array<uint8_t, 3> flop_cards,
    shared_ptr<const CardsClusterMap> cluster_map,
    int n_iterations,
    bool mp
) {
    vector<uint8_t> flop_vec{flop_cards[0], flop_cards[1], flop_cards[2]};

    vector<HandRange> alive_ranges;
    for (const auto& range : deal_ranges) {
        if (range.has_value()) {
            alive_ranges.push_back(*range);
        }
    }
    if (alive_ranges.size() != 2) {
        throw runtime_error("cache benchmark: expected exactly two alive player ranges");
    }

    auto canon_cache = make_shared<SinglePlayerCanonCache>();
    const auto canon_t0 = Clock::now();
    canon_cache->precompute(alive_ranges, flop_vec);
    const auto canon_t1 = Clock::now();

    auto equity_cache = make_shared<FirstPlayerEquityCache>();
    const auto equity_t0 = Clock::now();
    // Match JointHandRange alive-player order (BB seat 1, then UTG seat 2).
    equity_cache->precompute(
        *deal_ranges[1],
        *deal_ranges[2],
        flop_vec,
        Stage::FLOP,
        Stage::TURN
    );
    const auto equity_t1 = Clock::now();

    ActionKeyRegistry key_registry = ActionKeyRegistry::traverseTreeAssignIds(*hollow_root);
    auto cards_registry = make_shared<const CardsKeyRegistry>(
        CardsKeyRegistry::buildRegistry(
            deal_ranges,
            make_shared<CardsClusterKeyFromCanonCache>(cluster_map, canon_cache),
            flop_vec
        )
    );
    auto cfr_store = make_shared<BucketedCFRData>(key_registry, *cards_registry);
    ParallelHollowMCCFR parallel_mccfr(
        hollow_root,
        cfr_store,
        deal_ranges,
        flop_vec,
        cards_registry,
        equity_cache
    );

    const auto train_t0 = Clock::now();
    parallel_mccfr.run(static_cast<size_t>(n_iterations), /*batch_size=*/1, mp);
    const auto train_t1 = Clock::now();

    BenchResult result;
    result.precompute_canon_sec = chrono::duration<double>(canon_t1 - canon_t0).count();
    result.precompute_equity_sec = chrono::duration<double>(equity_t1 - equity_t0).count();
    result.train_sec = chrono::duration<double>(train_t1 - train_t0).count();
    result.num_infosets = cfr_store->numInfosets();
    return result;
}

void printResultBlock(
    const string& label,
    const BenchResult& result,
    int n_iterations
) {
    const double precompute_total =
        result.precompute_canon_sec + result.precompute_equity_sec;
    const double ms_per_iter = 1000.0 * result.train_sec / double(n_iterations);

    cout << label << "\n";
    if (precompute_total > 0.0) {
        cout << "  precompute canon:  "
             << log_utils::formatDouble(result.precompute_canon_sec, 3) << " s\n";
        cout << "  precompute equity: "
             << log_utils::formatDouble(result.precompute_equity_sec, 3) << " s\n";
        cout << "  precompute total:  "
             << log_utils::formatDouble(precompute_total, 3) << " s\n";
    } else {
        cout << "  precompute:        0.000 s (lazy runtime caches)\n";
    }
    cout << "  training:          "
         << log_utils::formatDouble(result.train_sec, 3) << " s ("
         << log_utils::formatDouble(ms_per_iter, 4) << " ms/iter)\n";
    cout << "  infosets:          " << result.num_infosets << "\n";
}

}  // namespace

int main(int argc, char** argv) {
    try {
        CliOpts opts{};

        CLI::App app{
            "Benchmark old lazy caches vs precomputed canon/equity caches "
            "on postflop ParallelHollowMCCFR"
        };
        app.add_option("-c,--clusters", opts.clusters_dir, "Cluster maps directory")
            ->required();
        app.add_option("--flop", opts.flop, "Flop cards, e.g. As6h7c")
            ->required()
            ->expected(-1);
        app.add_option("-n,--iterations", opts.n_iterations, "Training iterations per path")
            ->default_val(10000)
            ->check(CLI::PositiveNumber);
        app.add_option("--stack", opts.starting_stack_bb, "Starting stack in bb")
            ->default_val(20.0)
            ->check(CLI::PositiveNumber);
        app.add_option("--equity-data", opts.equity_data_dir, "Equity mph data root (optional)");
        app.add_flag("--no-turn-eq", opts.no_turn_eq, "Skip turn_mph_data when using --equity-data");
        app.add_flag("--mp", opts.mp, "Enable OpenMP in ParallelHollowMCCFR::run")
            ->default_val(true);

        app.parse(argc, argv);

        constexpr int n_players = 6;
        const array<uint8_t, 3> flop_cards = parseFlopCards(opts.flop);
        const vector<uint8_t> flop_vec{flop_cards[0], flop_cards[1], flop_cards[2]};

        cout << "=== Cache benchmark (postflop parallel MCCFR) ===\n";
        cout << "flop: " << formatFlop(flop_cards)
             << " | iterations: " << opts.n_iterations
             << " | mp: " << (opts.mp ? "on" : "off")
             << " | stack: " << opts.starting_stack_bb << "bb\n";

        const auto cluster_t0 = Clock::now();
        shared_ptr<CardsClusterMap> cluster_map = make_shared<CardsClusterMap>(
            CardsClusterMap::readCardsClusterMap(filesystem::path(opts.clusters_dir))
        );
        const auto cluster_t1 = Clock::now();
        cout << "cluster map load: "
             << log_utils::formatDouble(chrono::duration<double>(cluster_t1 - cluster_t0).count(), 3)
             << " s\n";

        const auto equity_init_t0 = Clock::now();
        if (opts.equity_data_dir) {
            EquityCalc::initializeDataFolder(
                filesystem::path(*opts.equity_data_dir),
                opts.no_turn_eq
            );
        } else {
            EquityCalc::initialize(nullopt, nullopt, nullopt);
        }
        const auto equity_init_t1 = Clock::now();
        cout << "equity init:      "
             << log_utils::formatDouble(
                    chrono::duration<double>(equity_init_t1 - equity_init_t0).count(), 3)
             << " s\n";

        shared_ptr<ActionIdAsChipsMapper> mapper =
            make_shared<ActionIdAsChipsMapper>(defaultBetRules());

        const int starting_stack_bb = int(opts.starting_stack_bb);
        if (double(starting_stack_bb) != opts.starting_stack_bb) {
            throw runtime_error("cache benchmark: --stack must be an integer");
        }

        int open_3bb = 3 * RoundNode::BIG_BLIND_SIZE;
        int call_2bb = 2 * RoundNode::BIG_BLIND_SIZE;
        vector<int> preflop_bets{open_3bb, -1, -1, -1, -1, call_2bb};

        vector<Hand> hands(n_players, EMPTY_HAND);
        const auto tree_t0 = Clock::now();
        shared_ptr<const RoundNode> flop_root = RoundNode::applyInitialActions(
            starting_stack_bb,
            n_players,
            mapper,
            hands,
            preflop_bets,
            flop_cards
        );
        HollowTreeBuilder builder;
        shared_ptr<HollowActionNode> hollow_root = builder.build(flop_root, nullptr, nullptr);
        const auto tree_t1 = Clock::now();
        cout << "tree build:       "
             << log_utils::formatDouble(chrono::duration<double>(tree_t1 - tree_t0).count(), 3)
             << " s\n\n";

        vector<optional<HandRange>> deal_ranges(n_players, nullopt);
        deal_ranges[1] = HandRange::createRangeFromWeights(makeBBCallCappedRangeWeights());
        deal_ranges[2] = HandRange::createRangeFromWeights(makeUtgOpenRangeWeights());

        cout << string(72, '-') << "\n";
        const BenchResult old_result = runOldPath(
            hollow_root,
            deal_ranges,
            flop_cards,
            cluster_map,
            opts.n_iterations,
            opts.mp
        );
        printResultBlock("OLD (CardsClusterKeyMap + TwoPlayerEquityMap)", old_result, opts.n_iterations);

        cout << string(72, '-') << "\n";
        const BenchResult new_result = runNewPath(
            hollow_root,
            deal_ranges,
            flop_cards,
            cluster_map,
            opts.n_iterations,
            opts.mp
        );
        printResultBlock(
            "NEW (SinglePlayerCanonCache + FirstPlayerEquityCache)",
            new_result,
            opts.n_iterations
        );

        const double old_ms = 1000.0 * old_result.train_sec / double(opts.n_iterations);
        const double new_ms = 1000.0 * new_result.train_sec / double(opts.n_iterations);
        const double precompute_total =
            new_result.precompute_canon_sec + new_result.precompute_equity_sec;

        cout << string(72, '-') << "\n";
        cout << "SUMMARY\n";
        if (new_result.train_sec > 0.0) {
            cout << "  training speedup (new vs old): "
                 << log_utils::formatDouble(old_result.train_sec / new_result.train_sec, 3)
                 << "x\n";
        }
        cout << "  total time old: "
             << log_utils::formatDouble(old_result.train_sec, 3) << " s\n";
        cout << "  total time new: "
             << log_utils::formatDouble(precompute_total + new_result.train_sec, 3)
             << " s (precompute + training)\n";
        if (old_ms > new_ms) {
            const double break_even_iters = precompute_total / ((old_ms - new_ms) / 1000.0);
            cout << "  break-even iterations (precompute pays off vs old): "
                 << log_utils::formatLongInt(size_t(break_even_iters + 0.5)) << "\n";
        } else {
            cout << "  break-even: precompute already paid off within this run\n";
        }
        cout << "  ms/iter delta (old - new): "
             << log_utils::formatDouble(old_ms - new_ms, 4) << " ms\n";

        return 0;
    } catch (const exception& e) {
        cerr << "FAIL: " << e.what() << endl;
        return 1;
    }
}
