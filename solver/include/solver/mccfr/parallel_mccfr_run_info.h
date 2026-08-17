#pragma once

#include "solver/mccfr/parallel_mccfr.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

using namespace std;


namespace hollow_mccfr {

struct ParallelMCCFRRunInfo {
    double main_loop_s = 0.0;
    double training_run_only_s = 0.0;

    size_t target_traversals_executed = 0;
    size_t deals_requested = 0;
    size_t threads_requested = 0;

    bool mp = false;
    size_t samples_per_sync = 1;
    size_t merge_groups = 0;

    optional<uint64_t> seed;
    optional<string> equity_data_dir;

    ParallelHollowMCCFR::Stats stats;
    
    filesystem::path toJson(const filesystem::path& output_dir) const;
};

}  // namespace hollow_mccfr
