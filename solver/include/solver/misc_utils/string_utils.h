#pragma once

#include <algorithm>
#include <cctype>
#include <iterator>
#include <ranges>
#include <string>

using namespace std;

inline string to_lower(const string& s) {
    string lower;
    ranges::transform(s, back_inserter(lower), ::tolower);
    return lower;
}
