#include "solver/misc_utils/regret_snapshot_paths.h"

#include <algorithm>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <system_error>

namespace regret_snapshot {

int parseIndexFromFileName(const string& name) {
    smatch m;
    if (!regex_match(name, m, kRegretDataFileRe)) {
        throw runtime_error(
            "regret_snapshot: expected filename regret_data_NNNNNNNN.bin, got: " + name
        );
    }
    return stoi(m[1].str());
}

vector<pair<filesystem::path, int>> getSnapshots(
    const filesystem::path& strategy_dir
) {
    error_code error_value;
    if (!filesystem::is_directory(strategy_dir, error_value)) {
        return {};
    }
    vector<pair<filesystem::path, int>> out;
    for (const auto& ent : filesystem::directory_iterator(strategy_dir, error_value)) {
        if (error_value) {
            break;
        }
        const string name = ent.path().filename().string();
        smatch m;
        if (!regex_match(name, m, kRegretDataFileRe)) {
            continue;
        }
        out.emplace_back(ent.path(), stoi(m[1].str()));
    }
    sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
    return out;
}

string regretDataFileName(int iter) {
    ostringstream name;
    name << kDataPrefix << setfill('0') << setw(8) << iter << kDataSuffix;
    return name.str();
}

filesystem::path getIndexedSnapshot(
    const filesystem::path& strategy_dir,
    const optional<int>& data_index
) {
    if (!data_index.has_value()) {
        throw runtime_error("regret_snapshot: getIndexedSnapshot requires data_index");
    }
    const filesystem::path p = strategy_dir / regretDataFileName(*data_index);
    if (!filesystem::is_regular_file(p)) {
        throw runtime_error(
            "regret_snapshot: expected file " + p.filename().string() + " under " + strategy_dir.string()
        );
    }
    return p;
}

filesystem::path getLatestSnapshot(const filesystem::path& strategy_dir) {
    vector<pair<filesystem::path, int>> snaps = getSnapshots(strategy_dir);
    if (snaps.empty()) {
        throw runtime_error("regret_snapshot: no snapshots under " + strategy_dir.string());
    }
    return snaps.back().first;
}

} // namespace regret_snapshot
