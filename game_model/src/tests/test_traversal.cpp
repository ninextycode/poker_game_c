#include <iostream>
#include "traversal/GraphTraversal.h"
#include "learning/SimplePokerNode.h"
#include "abstract/nodes/MonteCarloWrap.h"
using namespace std;


int main(int argc, char** argv) {
    shared_ptr<GameNode> poker_root_node = make_shared<SimplePokerNode>(
        HandData({6, 6}, 1, 2), Stage::SHOWDOWN
    );
    shared_ptr<GameNode> mc_poker_root_node = make_shared<MonteCarloWrap>(
        poker_root_node
    );

    
    GraphTraversal traversal(poker_root_node);
    cout << "n_nodes = " << traversal.getNodeCount() << endl;
    string out_filename = "poker_graph.json";
    traversal.exportGraph(out_filename);
    cout << "Graph exported to " << out_filename << endl;
    return 0;
}