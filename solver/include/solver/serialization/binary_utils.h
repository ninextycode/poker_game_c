#pragma once

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <istream>
#include <ostream>
#include <span>
#include <string_view>
#include <vector>
#include "round_view/action_history.h"

using namespace std;

// Serialization relies on the host's native byte order matching the
// little-endian file format (bit_cast/reinterpret_cast of raw bytes).
static_assert(endian::native == endian::little,
              "BinaryUtils requires a little-endian target");

class BinaryUtils {
public:
    template <typename T>
    static void append(vector<byte>& buf, T value);

    template <typename T>
    static T read(const vector<byte>& buf, size_t& idx);
    template <typename T>
    static T read(istream& in);
    template <typename T>
    static void appendVec(vector<byte>& buf, const vector<T>& v);
    template <typename T>
    static void appendSpan(vector<byte>& buf, span<const T> v);

    template <typename T>
    static vector<T> readVec(const vector<byte>& buf, size_t& idx);
    template <typename T>
    static vector<T> readVec(istream& in);

    static void writeRoundActions(vector<byte>& buf, const RoundActions& actions);
    static RoundActions readRoundActions(const vector<byte>& buf, size_t& idx);
    static void writeRoundActions(ostream& out, const RoundActions& actions);
    static RoundActions readRoundActions(istream& in);

    static void writeBlob(ostream& out, const vector<byte>& buf);
    static vector<byte> readBlob(istream& in);

    template <typename T>
    static T read(istream& in);
    template <typename T>
    static void write(ostream& out, T value);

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
