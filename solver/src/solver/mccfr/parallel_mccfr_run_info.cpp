#include "solver/mccfr/parallel_mccfr_run_info.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

using json = nlohmann::json;

namespace hollow_mccfr {

constexpr const char* kRunInfoSubdir = "run_info";
constexpr const char* kRunInfoFileStem = "run_info";
constexpr const char* kRunInfoFileExtension = ".json";
constexpr const char* kRunInfoTimestampFormat = "%Y%m%d_%H%M%S";
constexpr const char* kRunInfoGameInfoLink = "../game_information/game_info.json";

namespace {

string getDateTimeString() {
    chrono::system_clock::time_point now = chrono::system_clock::now();
    time_t time = chrono::system_clock::to_time_t(now);
    tm local_time{};
    if (localtime_r(&time, &local_time) == nullptr) {
        throw runtime_error("Failed to format local timestamp");
    }
    ostringstream oss;
    oss << put_time(&local_time, kRunInfoTimestampFormat);
    return oss.str();
}

filesystem::path getRunInfoPath(
    const filesystem::path& output_dir
) {
    filesystem::path run_info_dir = output_dir / kRunInfoSubdir;
    filesystem::create_directories(run_info_dir);
    string timestamp = getDateTimeString();
    string filename = string(kRunInfoFileStem) + "_" + timestamp + kRunInfoFileExtension;
    filesystem::path path = run_info_dir / filename;
    
    if (filesystem::exists(path)) throw runtime_error(
        "Run info file already exists: " + path.string()
    );

    return path;
}

}  // namespace

filesystem::path ParallelMCCFRRunInfo::toJson(
    const filesystem::path& output_dir
) const {
    json record_pool = nullptr;
    if (!stats.worker_record_pool_stats.empty()) {
        size_t peak_record_count = 0;
        size_t peak_record_capacity = 0;
        size_t growth_events = 0;
        json per_worker = json::array();

        for (const UpdateRecordPoolStats& worker : stats.worker_record_pool_stats) {
            peak_record_count = max(peak_record_count, worker.peak_record_count);
            peak_record_capacity = max(peak_record_capacity, worker.peak_record_capacity);
            growth_events += worker.growth_events;
            per_worker.push_back({
                {"peak_record_count", worker.peak_record_count},
                {"peak_record_capacity", worker.peak_record_capacity},
                {"growth_events", worker.growth_events},
            });
        }

        record_pool = {
            {"peak_record_count", peak_record_count},
            {"peak_record_capacity", peak_record_capacity},
            {"growth_events", growth_events},
            {"per_worker", std::move(per_worker)},
        };
    }

    json seed_json = seed.has_value() ? json(*seed) : json(nullptr);
    json equity_data_dir_json = equity_data_dir.has_value()
        ? json(*equity_data_dir)
        : json(nullptr);

    json run_info = {
        {"schema_version", 1},
        {"run", {
            {"run_wall_time_s", stats.run_wall_time_s},
            {"traversal_phase_wall_time_s", stats.traversal_phase_wall_time_s},
            {"reduction_wall_time_s", stats.reduction_wall_time_s},
            {"traversal_busy_time_s", stats.traversal_busy_time_s},
            {"main_loop_s", main_loop_s},
            {"training_run_only_s", training_run_only_s},
        }},
        {"counts", {
            {"deals_requested", deals_requested},
            {"deals_executed", stats.deals_executed},
            {"target_traversals_executed", target_traversals_executed},
            {"records_accumulated", stats.records_accumulated},
            {"cycles", stats.cycles},
        }},
        {"threads", {
            {"requested", threads_requested},
            {"n_run_threads", stats.n_run_threads},
            {"mp", mp},
            {"samples_per_sync", samples_per_sync},
            {"merge_groups", merge_groups},
        }},
        {"build", {
            {"ndebug",
            #ifdef NDEBUG
                true
            #else
                false
            #endif
            },
            {"ntiming",
            #ifdef NTIMING
                true
            #else
                false
            #endif
            },
        }},
        {"config", {
            {"seed", std::move(seed_json)},
            {"equity_data_dir", std::move(equity_data_dir_json)},
        }},
        {"record_pool", std::move(record_pool)},
        {"game_info", kRunInfoGameInfoLink},
    };

    filesystem::path output_file = getRunInfoPath(output_dir);

    ofstream out(output_file);
    if (!out) {
        throw runtime_error(
            "Failed to open JSON for write: " + output_file.string()
        );
    }
    out << run_info.dump(2);
    if (!out) {
        throw runtime_error(
            "Failed to write JSON: " + output_file.string()
        );
    }
    return output_file;
}

}  // namespace hollow_mccfr
