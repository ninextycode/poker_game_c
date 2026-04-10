#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <istream>
#include <ostream>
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

    static void writeU64(ofstream& out, uint64_t v);
    static uint64_t readU64(ifstream& in);
    static void writeBlob(ofstream& out, const vector<byte>& buf);
    static vector<byte> readBlob(ifstream& in);

    /** Little-endian u64, byte-per-byte (portable; matches flop map tools). */
    static uint64_t readU64Le(istream& in);
    static void writeU64Le(ostream& out, uint64_t v);
    static float readF32Le(istream& in);
    static void writeF32Le(ostream& out, float v);
};

#include "solver/binary_utils/binary_utils.hpp"
