#pragma once

#include <chrono>
#include <cstdint>
#include <functional>

using namespace std;

struct TreeBuildProgress {
    uint64_t round_nodes_visited = 0;
    uint64_t terminal_nodes_built = 0;
    uint64_t decision_nodes_built = 0;
    uint64_t chance_nodes_built = 0;
    uint64_t skip_hand_deal_nodes_built = 0;
    /** mixed_cards::TreeBuilder: current DFS pending-node stack depth; else 0 */
    uint64_t pending_stack_size = 0;
    chrono::steady_clock::time_point start_time;
};

using ProgressCallback = function<void(const TreeBuildProgress&)>;