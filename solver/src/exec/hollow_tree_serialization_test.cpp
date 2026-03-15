#include "solver/hollow_tree_builder.h"
#include "solver/hollow_round_node.h"
#include "solver/round_node.h"
#include "solver/action_id_as_chips_rules.h"

#include <chrono>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <memory>
#include <queue>
#include <string>

using namespace std;
using clk = chrono::steady_clock;

// ---------------------------------------------------------------------------
// Tree construction
// ---------------------------------------------------------------------------

static ActionIdAsChipsMapper::BetSizeRules makeBetSizeRules() {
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

    return rules;
}

static shared_ptr<HollowActionNode> buildTree(int n_players, double starting_stack_bb) {
    auto root = make_shared<RoundNode>(
        starting_stack_bb, n_players,
        make_shared<ActionIdAsChipsMapper>(makeBetSizeRules())
    );

    shared_ptr<ClusterCardsKeyStore> cards_key_store(nullptr);
    shared_ptr<PlayerEquityStore> player_equity_store(nullptr);

    HollowTreeBuilder builder;
    return builder.build(root, cards_key_store, player_equity_store);
}

// ---------------------------------------------------------------------------
// Tree comparison (BFS, fail-fast on first mismatch)
// ---------------------------------------------------------------------------

static bool compareTrees(const shared_ptr<HollowRoundNode>& original,
                         const shared_ptr<HollowRoundNode>& restored,
                         uint64_t& action_count,
                         uint64_t& terminal_count) {
    queue<pair<shared_ptr<HollowRoundNode>, shared_ptr<HollowRoundNode>>> q;
    q.push({original, restored});

    while (!q.empty()) {
        auto [orig, rest] = q.front();
        q.pop();

        if (orig->isTerminal() != rest->isTerminal()) {
            cerr << "MISMATCH: node type differs (terminal vs action)\n";
            return false;
        }

        if (orig->isTerminal()) {
            ++terminal_count;
            auto* orig_term = static_cast<HollowTerminalNode*>(orig.get());
            auto* rest_term = static_cast<HollowTerminalNode*>(rest.get());
            if (!(*orig_term == *rest_term)) {
                cerr << "MISMATCH: terminal node data differs\n";
                return false;
            }
        } else {
            ++action_count;
            auto* orig_act = static_cast<HollowActionNode*>(orig.get());
            auto* rest_act = static_cast<HollowActionNode*>(rest.get());

            if (!(orig_act->getActionKey() == rest_act->getActionKey())) {
                cerr << "MISMATCH: action key differs\n";
                return false;
            }
            if (orig_act->getChildrenActions() != rest_act->getChildrenActions()) {
                cerr << "MISMATCH: children actions differ\n";
                return false;
            }
            if (orig_act->getChildren().size() != rest_act->getChildren().size()) {
                cerr << "MISMATCH: children count differs\n";
                return false;
            }

            for (size_t i = 0; i < orig_act->getChildren().size(); i++) {
                q.push({orig_act->getChildren()[i], rest_act->getChildren()[i]});
            }
        }
    }
    return true;
}

// ---------------------------------------------------------------------------
// Metadata comparison
// ---------------------------------------------------------------------------

static bool compareMetadata(
    int n_players, int starting_stack_bb,
    const ActionIdAsChipsMapper::BetSizeRules& rules,
    const GameTreeData& data
) {
    bool ok = true;
    if (data.n_players != n_players) {
        cerr << "MISMATCH: n_players " << n_players << " vs " << data.n_players << "\n";
        ok = false;
    }
    if (data.starting_stack_bb != starting_stack_bb) {
        cerr << "MISMATCH: starting_stack_bb " << starting_stack_bb
             << " vs " << data.starting_stack_bb << "\n";
        ok = false;
    }
    if (!(data.bet_size_rules == rules)) {
        cerr << "MISMATCH: bet_size_rules differ\n";
        ok = false;
    }
    return ok;
}

// ---------------------------------------------------------------------------
// Main
// ---------------------------------------------------------------------------

int main() {
    constexpr int n_players = 3;
    constexpr int starting_stack_bb = 25;
    auto rules = makeBetSizeRules();
    string filename = "./game_tree_test.bin";
    bool all_pass = true;

    // --- Test 1: full tree round-trip ---
    {
        cout << "=== Test 1: full tree round-trip ===\n";

        cout << "Building " << n_players << "-player " << starting_stack_bb << "bb hollow tree...\n";
        auto t0 = clk::now();
        auto root = buildTree(n_players, starting_stack_bb);
        cout << "  build time: " << fixed << setprecision(2)
             << chrono::duration<double>(clk::now() - t0).count() << "s\n";

        cout << "Serializing...\n";
        t0 = clk::now();
        uint64_t num_nodes = SerializationUtils::writeTreeToFile(
            filename, n_players, starting_stack_bb, rules, root
        );
        cout << "  nodes written: " << num_nodes << "  write time: "
             << fixed << setprecision(2)
             << chrono::duration<double>(clk::now() - t0).count() << "s\n";

        cout << "Deserializing...\n";
        t0 = clk::now();
        auto data = SerializationUtils::readTreeFromFile(filename);
        cout << "  read time: " << fixed << setprecision(2)
             << chrono::duration<double>(clk::now() - t0).count() << "s\n";

        bool meta_ok = compareMetadata(n_players, starting_stack_bb, rules, data);

        if (!data.root) {
            cerr << "FAIL: deserialized root is null\n";
            all_pass = false;
        } else {
            uint64_t action_count = 0, terminal_count = 0;
            bool tree_ok = compareTrees(root, data.root, action_count, terminal_count);

            cout << "  action nodes:   " << action_count << "\n"
                 << "  terminal nodes: " << terminal_count << "\n";

            bool pass = meta_ok && tree_ok;
            cout << "  STATUS: " << (pass ? "PASS" : "FAIL") << "\n\n";
            if (!pass) all_pass = false;
        }
    }

    // --- Test 2: null root (metadata-only) round-trip ---
    {
        cout << "=== Test 2: null root (metadata-only) round-trip ===\n";

        SerializationUtils::writeTreeToFile(
            filename, n_players, starting_stack_bb, rules, nullptr
        );

        auto data = SerializationUtils::readTreeFromFile(filename);

        bool meta_ok = compareMetadata(n_players, starting_stack_bb, rules, data);
        bool root_null = (data.root == nullptr);
        if (!root_null) {
            cerr << "FAIL: expected null root but got non-null\n";
        }

        bool pass = meta_ok && root_null;
        cout << "  STATUS: " << (pass ? "PASS" : "FAIL") << "\n\n";
        if (!pass) all_pass = false;
    }

    cout << "=== Overall: " << (all_pass ? "PASS" : "FAIL") << " ===\n";
    return all_pass ? 0 : 1;
}
