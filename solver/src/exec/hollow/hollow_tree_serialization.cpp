#include "solver/hollow_node/hollow_tree_builder.h"
#include "solver/hollow_node/hollow_round_node.h"
#include "solver/serialization/serialization_utils.h"
#include "solver/game_node/round_node.h"
#include "solver/game_node/action_id_as_chips_rules.h"

#include <chrono>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <memory>
#include <string>

using namespace std;
using clk = chrono::steady_clock;

static double elapsed_sec(clk::time_point t0) {
    return chrono::duration<double>(clk::now() - t0).count();
}

static void log(const string& msg) {
    cout << "[serialization] " << msg << endl;
}

static void log(const string& msg, clk::time_point t0) {
    cout << "[serialization] " << msg
         << " (" << fixed << setprecision(2) << elapsed_sec(t0) << "s)" << endl;
}

static void log_build_progress(const TreeBuildProgress& progress) {
    cout << "[serialization] building... "
         << "visited=" << progress.round_nodes_visited
         << " terminals=" << progress.terminal_nodes_built
         << " decisions=" << progress.decision_nodes_built
         << " elapsed=" << fixed << setprecision(2)
         << elapsed_sec(progress.start_time) << "s" << endl;
}

// ---------------------------------------------------------------------------
// Tree construction
// ---------------------------------------------------------------------------

static GameTreeData buildGameTreeData(int n_players, int starting_stack_bb) {
    ActionIdAsChipsMapper::BetSizeRules rules;
    rules.preflop_bet_sizes_bb = {3.0};
    rules.flop_bet_sizes_p_pot  = {0.33, 0.75};
    rules.turn_bet_sizes_p_pot  = {0.66, 1.25};
    rules.river_bet_sizes_p_pot = {0.66, 1.25};

    rules.preflop_raise_size_p_bet = {3.0};
    rules.flop_raise_size_p_bet    = {3.0};
    rules.turn_raise_size_p_bet    = {3.0};
    rules.river_raise_size_p_bet   = {3.0};

    rules.epsilon_merge_threshold = 0.05;
    rules.min_spr_for_allin = 0.4;
    rules.add_geometric_bet = true;
    rules.add_geometric_raise = false;
    rules.add_min_raise = false;

    rules.max_preflop_n_bet = 4;
    rules.max_flop_n_raise = 2;
    rules.max_turn_n_raise = 2;
    rules.max_river_n_raise = 2;

    auto round_root = make_shared<RoundNode>(
        starting_stack_bb, n_players,
        make_shared<ActionIdAsChipsMapper>(rules)
    );

    shared_ptr<ClusterCardsKeyStore> cards_key_store(nullptr);
    shared_ptr<PlayerEquityStore> player_equity_store(nullptr);

    HollowTreeBuilder builder;
    auto root = builder.build(
        round_root, cards_key_store, player_equity_store,
        log_build_progress, 500000
    );

    return GameTreeData{n_players, starting_stack_bb, rules, root};
}

// ---------------------------------------------------------------------------
// Main
// ---------------------------------------------------------------------------

static void printUsage(const char* prog) {
    cerr << "Usage: " << prog << " <n_players> <stack_bb> [output_dir]\n"
         << "  n_players  : 2-9\n"
         << "  stack_bb   : starting stack in big blinds\n"
         << "  output_dir : output directory (default: ./)\n";
}

int main(int argc, char** argv) {
    if (argc < 3) {
        printUsage(argv[0]);
        return 1;
    }

    int n_players = atoi(argv[1]);
    if (n_players < 2 || n_players > 9) {
        cerr << "Error: n_players must be between 2 and 9, got " << n_players << "\n";
        return 1;
    }

    double stack_bb = atof(argv[2]);
    if (stack_bb <= 0) {
        cerr << "Error: stack_bb must be positive, got " << stack_bb << "\n";
        return 1;
    }

    string output_dir = (argc >= 4) ? argv[3] : ".";
    if (!output_dir.empty() && output_dir.back() != '/') {
        output_dir += '/';
    }

    string filename = output_dir + "game_tree_" + to_string(n_players)
                    + "_players_" + to_string(static_cast<int>(stack_bb)) + "bb.bin";

    log("building " + to_string(n_players) + "-player "
        + to_string(static_cast<int>(stack_bb)) + "bb hollow tree...");
    auto t0 = clk::now();
    auto data = buildGameTreeData(n_players, static_cast<int>(stack_bb));
    log("build complete", t0);

    log("serializing tree to " + filename + "...");
    t0 = clk::now();
    uint64_t num_nodes = SerializationUtils::writeTreeToFile(
        filename,
        data.game_header.n_players,
        data.game_header.starting_stack_bb,
        data.game_header.bet_size_rules,
        data.root
    );
    log("wrote " + to_string(num_nodes) + " nodes", t0);

    return 0;
}
