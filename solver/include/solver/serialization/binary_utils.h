#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <istream>
#include <ostream>
#include <span>
#include <string_view>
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
    static void appendSpan(vector<byte>& buf, span<const T> v);

    template <typename T>
    static vector<T> readVec(const vector<byte>& buf, size_t& idx);

    static void appendRoundActions(vector<byte>& buf, const RoundActions& actions);
    static RoundActions readRoundActions(const vector<byte>& buf, size_t& idx);

    static void writeBlob(ofstream& out, const vector<byte>& buf);
    static vector<byte> readBlob(ifstream& in);

    static uint64_t readU64(istream& in);
    static void writeU64(ostream& out, uint64_t v);
    static uint32_t readU32(istream& in);
    static void writeU32(ostream& out, uint32_t v);
    static float readF32(istream& in);
    static void writeF32(ostream& out, float v);

    static void readExpectMagic8(istream& in, array<char, 8> const& expected, string_view context);
    static bool readCheckMagic8(istream& in, array<char, 8> const& expected);
    static void writeMagic8(ostream& out, array<char, 8> const& magic);
    static void ensureNoTrailingData(istream& in, string_view context);

    static uint64_t uintFromBytes(uint8_t const* p, size_t n) noexcept;

    template <size_t N>
    static uint64_t uintFromBytes(uint8_t const* p) noexcept;

    template <size_t N>
    static void uintToBytes(uint64_t v, uint8_t* p) noexcept;

    template <size_t N>
    static array<uint8_t, N> packUint(uint64_t id);
    template <size_t N>
    static uint64_t unpackUint(array<uint8_t, N> const& k) noexcept;
};

#include "solver/serialization/binary_utils.hpp"
