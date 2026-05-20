#include "solver/misc_utils/log_utils.h"

#include <chrono>
#include <iomanip>
#include <iostream>
#include <string>

using namespace std;

namespace log_utils {

string formatLongInt(size_t n) {
    const string digits = to_string(n);
    const size_t len = digits.size();
    size_t lead = len % 3;
    if (lead == 0) {
        lead = 3;
    }
    string out;
    out.reserve(len + len / 3);
    for (size_t i = 0; i < len;) {
        if (i > 0) { out += ','; }
        const size_t chunk = (i == 0) ? lead : size_t{3};
        out.append(digits, i, chunk);
        i += chunk;
    }
    return out;
}

string formatDouble(double d, int precision) {
    stringstream ss;
    ss << fixed << setprecision(precision) << d;
    return ss.str();
}

void logTreeBuildFn(const TreeBuildProgress& p) {
    const double sec =
        chrono::duration<double>(chrono::steady_clock::now() - p.start_time).count();
    cout << "  progress: round_nodes_visited=" << p.round_nodes_visited
              << " terminal_nodes_built=" << p.terminal_nodes_built
              << " decision_nodes_built=" << p.decision_nodes_built
              << " chance_nodes_built=" << p.chance_nodes_built
              << " skip_hand_deal_nodes_built=" << p.skip_hand_deal_nodes_built
              << " pending_stack_size=" << p.pending_stack_size << " elapsed_s=" << fixed
              << setprecision(1) << sec << "\n"
              << flush;
}

}  // namespace log_utils
