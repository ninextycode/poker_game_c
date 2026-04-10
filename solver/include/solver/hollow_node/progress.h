#pragma once

#include <chrono>
#include <cstdint>

using namespace std;

struct TreeBuildProgress {
    uint64_t round_nodes_visited = 0;
    uint64_t terminal_nodes_built = 0;
    uint64_t decision_nodes_built = 0;
    uint64_t chance_nodes_built = 0;
    uint64_t skip_hand_deal_nodes_built = 0;
    chrono::steady_clock::time_point start_time;
};

