#pragma once

#include "solver/hollow_node/progress.h"

#include <cstddef>
#include <string>

using namespace std;

namespace log_utils {

/** Decimal digits grouped from the left as 3s, separated by commas (e.g. 1,234,567). */
string formatLongInt(size_t n);

string formatDouble(double d, int precision);

void logTreeBuildFn(const TreeBuildProgress& p);

}  // namespace log_utils
