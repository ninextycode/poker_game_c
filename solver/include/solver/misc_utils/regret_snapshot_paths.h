#pragma once

#include <filesystem>
#include <optional>
#include <regex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace std;


namespace regret_snapshot {

    /** regret_data_NNNNNNNN.bin listing and path resolution (shared by strategy_vs_* execs). */
    constexpr const char* kDataPrefix = "regret_data_";
    constexpr const char* kDataSuffix = ".bin";

    constexpr string_view kRegretDataFilePattern = R"(^regret_data_(\d{8})\.bin$)";

    inline const regex kRegretDataFileRe(kRegretDataFilePattern.data());

    /** Parses the 8-digit iteration from a regret_data_########.bin filename; throws if it does not match. */
    int parseIndexFromFileName(const string& name);

    vector<pair<filesystem::path, int>> getSnapshots(
        const filesystem::path& strategy_dir
    );

    string regretDataFileName(int iter);

    filesystem::path getIndexedSnapshot(
        const filesystem::path& strategy_dir,
        const optional<int>& data_index
    );

    filesystem::path getLatestSnapshot(const filesystem::path& strategy_dir);

}  // namespace regret_snapshot