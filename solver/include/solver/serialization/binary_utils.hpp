#pragma once

#include <algorithm>
#include <istream>
#include <stdexcept>
#include <type_traits>

#include "solver/serialization/binary_utils.h"

template <typename T>
void BinaryUtils::append(vector<byte>& buf, T value) {
    auto bytes = bit_cast<array<byte, sizeof(T)>>(value);
    buf.insert(buf.end(), bytes.begin(), bytes.end());
}

template <typename T>
T BinaryUtils::read(const vector<byte>& buf, size_t& idx) {
    if (idx + sizeof(T) > buf.size()) {
        throw runtime_error("BinaryUtils::read: buffer out of range");
    }
    array<byte, sizeof(T)> bytes;
    copy_n(&buf[idx], sizeof(T), bytes.begin());
    idx += sizeof(T);
    return bit_cast<T>(bytes);
}

template <typename T>
T BinaryUtils::read(istream& in) {
    static_assert(is_trivially_copyable_v<T>);
    array<char, sizeof(T)> bytes;
    if (!in.read(bytes.data(), sizeof(T))) {
        throw runtime_error("BinaryUtils::read: short read");
    }
    return bit_cast<T>(bytes);
}


template <typename T>
void BinaryUtils::appendSpan(vector<byte>& buf, span<const T> v) {
    static_assert(is_trivially_copyable_v<T>);
    append<int>(buf, static_cast<int>(v.size()));
    const byte* p = reinterpret_cast<const byte*>(v.data());
    buf.insert(buf.end(), p, p + v.size_bytes());
}

template <typename T>
void BinaryUtils::appendVec(vector<byte>& buf, const vector<T>& v) {
    appendSpan(buf, span<const T>(v));
}

template <typename T>
vector<T> BinaryUtils::readVec(const vector<byte>& buf, size_t& idx) {
    const int n = read<int>(buf, idx);
    if (n < 0) {
        throw runtime_error("BinaryUtils::readVec: negative count");
    }
    vector<T> v(static_cast<size_t>(n));
    for (int i = 0; i < n; i++) { v[i] = read<T>(buf, idx); }
    return v;
}

template <typename T>
vector<T> BinaryUtils::readVec(istream& in) {
    static_assert(is_trivially_copyable_v<T>);
    int n = read<int>(in);
    if (n < 0) {
        throw runtime_error("BinaryUtils::readVec: negative count");
    }
    vector<T> v(static_cast<size_t>(n));
    if (n > 0 && !in.read(
        reinterpret_cast<char*>(v.data()),
        static_cast<std::streamsize>(v.size() * sizeof(T))
    )) {
        throw runtime_error("BinaryUtils::readVec: short read");
    }
    return v;
}

template <size_t N>
uint64_t BinaryUtils::uintFromBytes(uint8_t const* p) noexcept {
    static_assert(N > 0 && N <= 8);
    return uintFromBytes(p, N);
}

template <size_t N>
void BinaryUtils::uintToBytes(uint64_t v, uint8_t* p) noexcept {
    static_assert(N > 0 && N <= 8);
    for (size_t i = 0; i < N; ++i) {
        p[i] = static_cast<uint8_t>((v >> (8 * i)) & 0xff);
    }
}

template <size_t N>
array<uint8_t, N> BinaryUtils::packUint(uint64_t id) {
    static_assert(N > 0 && N <= 8);
    if constexpr (N < 8) {
        constexpr uint64_t k_max = (1ULL << (8 * N)) - 1ULL;
        if (id > k_max) {
            throw runtime_error("BinaryUtils::packUint: value too large");
        }
    }
    array<uint8_t, N> k{};
    uintToBytes<N>(id, k.data());
    return k;
}

template <size_t N>
uint64_t BinaryUtils::unpackUint(array<uint8_t, N> const& k) noexcept {
    static_assert(N > 0 && N <= 8);
    return uintFromBytes<N>(k.data());
}

template <typename T>
void BinaryUtils::write(ostream& out, T value) {
    static_assert(is_trivially_copyable_v<T>);
    const auto bytes = bit_cast<array<char, sizeof(T)>>(value);
    out.write(bytes.data(), sizeof(T));
}