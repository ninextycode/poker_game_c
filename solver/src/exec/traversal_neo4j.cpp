#include <iostream>
#include <fstream>
#include "abstract/nodes/monte_carlo_wrap.h"
#include "solver/action_id_as_chips_rules.h"
#include "traversal/graph_traversal.h"
#include "solver/round_node.h"
#include "neo4j/neo4j_traversal.h"
using namespace std;

pair<string, string> readNeo4jAuth(const string& auth_file_path) {
    ifstream file(auth_file_path);
    if (!file.is_open()) {
        throw runtime_error("Could not open auth file: " + auth_file_path);
    }
    
    string line;
    getline(file, line);
    
    size_t slash_pos = line.find('/');
    if (slash_pos == string::npos) {
        throw runtime_error("Invalid auth file format. Expected: username/password");
    }
    
    string username = line.substr(0, slash_pos);
    string password = line.substr(slash_pos + 1);
    
    // Trim any trailing whitespace/newlines
    while (!password.empty() && (password.back() == '\n' || password.back() == '\r' || password.back() == ' ')) {
        password.pop_back();
    }
    
    return {username, password};
}

int main(int argc, char** argv) {
    ActionIdAsChipsMapper::BetSizeRules bet_size_rules;
    bet_size_rules.preflop_bet_sizes_bb = {2.0, 2.0004, 3};
    bet_size_rules.flop_bet_sizes_p_pot = {0.33};
    bet_size_rules.turn_bet_sizes_p_pot = {0.33};
    bet_size_rules.river_bet_sizes_p_pot = {0.33};

    bet_size_rules.preflop_raise_size_p_bet = {3.0};
    bet_size_rules.flop_raise_size_p_bet = {3.0};
    bet_size_rules.turn_raise_size_p_bet = {3.0};
    bet_size_rules.river_raise_size_p_bet = {3.0};

    bet_size_rules.min_spr_for_allin = 0.35;
    bet_size_rules.add_geometric_bet = true;
    bet_size_rules.add_geometric_raise = false;
    bet_size_rules.add_min_raise = false;

    bet_size_rules.epsilon_merge_threshold = 0.05;

    shared_ptr<PokerRoundNode> poker_root_node = make_shared<PokerRoundNode>(
        100, 2, make_shared<ActionIdAsChipsMapper>(bet_size_rules)
    );
    auto mc_poker_root_node = make_shared<MonteCarloWrap<PokerRoundNode>>(poker_root_node);

    int depth_limit = 15;
    GraphTraversal<MonteCarloWrap<PokerRoundNode>> traversal(mc_poker_root_node, depth_limit);
    cout << "n_nodes = " << traversal.getNodeCount() << endl;

    // Read Neo4j credentials
    auto [neo4j_user, neo4j_pass] = readNeo4jAuth("secrets/neo4j/neo4j_auth.txt");
    
    // Write to Neo4j
    Neo4jTraversalWriter neo4j_writer(traversal);
    neo4j_writer.setUrl("http://localhost:7474/db/neo4j/tx/commit");
    neo4j_writer.setAuth(neo4j_user, neo4j_pass);
    neo4j_writer.setRelationshipType("Action");
    neo4j_writer.setBatchSize(500);
    
    cout << "Writing graph to Neo4j..." << endl;
    size_t round_id = neo4j_writer.write();
    cout << "Graph written to Neo4j with round_id = " << round_id << endl;

    return 0;
}
