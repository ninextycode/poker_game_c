#include "solver/mccfr/parallel_mccfr_run_info.h"

#include <nlohmann/json.hpp>
#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <regex>
#include <string>

using json = nlohmann::json;
using namespace hollow_mccfr;
using namespace std;
namespace fs = std::filesystem;

namespace {

fs::path runInfoOutputDir(const string& suffix) {
    auto stamp = chrono::steady_clock::now().time_since_epoch().count();
    return fs::temp_directory_path()
        / ("parallel_mccfr_run_info_" + to_string(stamp) + "_" + suffix);
}

ParallelHollowMCCFR::Stats makeStats() {
    ParallelHollowMCCFR::Stats stats;
    stats.records_accumulated = 1234567;
    stats.cycles = 52084;
    stats.deals_executed = 2500000;
    stats.n_run_threads = 16;
    stats.run_wall_time_s = 10.125;
    stats.traversal_phase_wall_time_s = 8.25;
    stats.reduction_wall_time_s = 1.5;
    stats.traversal_busy_time_s = 100.75;
    stats.worker_record_pool_stats = {
        {.peak_record_count = 100, .peak_record_capacity = 128, .growth_events = 2},
        {.peak_record_count = 150, .peak_record_capacity = 256, .growth_events = 3},
    };
    return stats;
}

ParallelMCCFRRunInfo makeRunInfo(ParallelHollowMCCFR::Stats stats) {
    return {
        .main_loop_s = 12.5,
        .training_run_only_s = 10.25,
        .target_traversals_executed = 5000000,
        .deals_requested = 2500000,
        .threads_requested = 16,
        .mp = true,
        .samples_per_sync = 3,
        .merge_groups = 4,
        .seed = 17,
        .equity_data_dir = "data/final_mph",
        .stats = std::move(stats),
    };
}

}  // namespace

TEST(ParallelMCCFRRunInfoTests, SerializesAllFieldsAndAggregatesWorkerPools) {
    fs::path output_dir = runInfoOutputDir("round_trip");
    ParallelHollowMCCFR::Stats stats = makeStats();
    ParallelMCCFRRunInfo run_info = makeRunInfo(stats);

    fs::path output_file = run_info.toJson(output_dir);
    json result = json::parse(ifstream(output_file));
    fs::remove_all(output_dir);

    EXPECT_EQ(result["schema_version"], 1);
    EXPECT_DOUBLE_EQ(result["run"]["run_wall_time_s"], stats.run_wall_time_s);
    EXPECT_DOUBLE_EQ(result["run"]["traversal_phase_wall_time_s"], stats.traversal_phase_wall_time_s);
    EXPECT_DOUBLE_EQ(result["run"]["reduction_wall_time_s"], stats.reduction_wall_time_s);
    EXPECT_DOUBLE_EQ(result["run"]["traversal_busy_time_s"], stats.traversal_busy_time_s);
    EXPECT_DOUBLE_EQ(result["run"]["main_loop_s"], run_info.main_loop_s);
    EXPECT_DOUBLE_EQ(result["run"]["training_run_only_s"], run_info.training_run_only_s);
    EXPECT_EQ(result["counts"]["deals_requested"], run_info.deals_requested);
    EXPECT_EQ(result["counts"]["deals_executed"], stats.deals_executed);
    EXPECT_EQ(result["counts"]["target_traversals_executed"], run_info.target_traversals_executed);
    EXPECT_EQ(result["counts"]["records_accumulated"], stats.records_accumulated);
    EXPECT_EQ(result["counts"]["cycles"], stats.cycles);
    EXPECT_EQ(result["threads"]["requested"], run_info.threads_requested);
    EXPECT_EQ(result["threads"]["n_run_threads"], stats.n_run_threads);
    EXPECT_EQ(result["threads"]["mp"], run_info.mp);
    EXPECT_EQ(result["threads"]["samples_per_sync"], run_info.samples_per_sync);
    EXPECT_EQ(result["threads"]["merge_groups"], run_info.merge_groups);
    EXPECT_EQ(result["config"]["seed"], *run_info.seed);
    EXPECT_EQ(result["config"]["equity_data_dir"], *run_info.equity_data_dir);
    EXPECT_EQ(result["game_info"], "../game_information/game_info.json");
    EXPECT_EQ(result["record_pool"]["peak_record_count"], 150);
    EXPECT_EQ(result["record_pool"]["peak_record_capacity"], 256);
    EXPECT_EQ(result["record_pool"]["growth_events"], 5);
    ASSERT_EQ(result["record_pool"]["per_worker"].size(), 2);
}

TEST(ParallelMCCFRRunInfoTests, EmptyWorkerPoolSerializesAsNull) {
    fs::path output_dir = runInfoOutputDir("empty_pool");
    ParallelHollowMCCFR::Stats stats = makeStats();
    stats.worker_record_pool_stats.clear();
    ParallelMCCFRRunInfo run_info = makeRunInfo(std::move(stats));

    fs::path output_file;
    ASSERT_NO_THROW(output_file = run_info.toJson(output_dir));
    json result = json::parse(ifstream(output_file));
    fs::remove_all(output_dir);

    EXPECT_TRUE(result["record_pool"].is_null());
}

TEST(ParallelMCCFRRunInfoTests, AbsentSeedSerializesAsNull) {
    fs::path output_dir = runInfoOutputDir("null_seed");
    ParallelMCCFRRunInfo run_info = makeRunInfo(makeStats());
    run_info.seed = nullopt;

    fs::path output_file = run_info.toJson(output_dir);
    json result = json::parse(ifstream(output_file));
    fs::remove_all(output_dir);

    EXPECT_TRUE(result["config"]["seed"].is_null());
}

TEST(ParallelMCCFRRunInfoTests, IntegerCountsHaveNoThousandsSeparators) {
    fs::path output_dir = runInfoOutputDir("raw_integer");
    fs::path output_file = makeRunInfo(makeStats()).toJson(output_dir);
    ifstream input(output_file);
    string raw((istreambuf_iterator<char>(input)), istreambuf_iterator<char>());
    fs::remove_all(output_dir);

    EXPECT_NE(raw.find("2500000"), string::npos);
    EXPECT_EQ(raw.find("2,500,000"), string::npos);
}

TEST(ParallelMCCFRRunInfoTests, AbsentEquityDataDirSerializesAsNull) {
    fs::path output_dir = runInfoOutputDir("null_equity_data_dir");
    ParallelMCCFRRunInfo run_info = makeRunInfo(makeStats());
    run_info.equity_data_dir = nullopt;

    fs::path output_file = run_info.toJson(output_dir);
    json result = json::parse(ifstream(output_file));
    fs::remove_all(output_dir);

    EXPECT_TRUE(result["config"]["equity_data_dir"].is_null());
}

TEST(ParallelMCCFRRunInfoTests, CreatesRunInfoDirectory) {
    fs::path output_dir = runInfoOutputDir("creates_dir");
    fs::path output_file = makeRunInfo(makeStats()).toJson(output_dir);

    EXPECT_EQ(output_file.parent_path().filename(), "run_info");
    EXPECT_TRUE(fs::is_regular_file(output_file));
    fs::remove_all(output_dir);
}

TEST(ParallelMCCFRRunInfoTests, UsesTimestampedRunInfoFilename) {
    fs::path output_dir = runInfoOutputDir("timestamp_name");
    fs::path output_file = makeRunInfo(makeStats()).toJson(output_dir);
    const string filename = output_file.filename().string();
    EXPECT_TRUE(regex_match(
        filename,
        regex(R"(run_info_\d{8}_\d{6}(?:_\d{2})?\.json)")
    ));
    fs::remove_all(output_dir);
}

