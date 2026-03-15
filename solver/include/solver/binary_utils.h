#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <vector>
#include "round_view/action_history.h"

using namespace std;

class BinaryUtils {
public:
    template <typename T>
    static void append(vector<byte>& buf, T value);

    template <typename T>
    static T read(const vector<byte>& buf, size_t& idx);

    template <typename T>
    static void appendVec(vector<byte>& buf, const vector<T>& v);

    template <typename T>
    static vector<T> readVec(const vector<byte>& buf, size_t& idx);

    static void appendRoundActions(vector<byte>& buf, const RoundActions& actions);
    static RoundActions readRoundActions(const vector<byte>& buf, size_t& idx);
};

#include "solver/binary_utils.hpp"
