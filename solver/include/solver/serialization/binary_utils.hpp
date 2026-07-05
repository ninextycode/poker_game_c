#pragma once

#include <algorithm>
#include <stdexcept>

#include "solver/serialization/binary_utils.h"

template <typename T>
void BinaryUtils::append(vector<byte>& buf, T value) {
    auto bytes = bit_cast<array<byte, sizeof(T)>>(value);
    buf.insert(buf.end(), bytes.begin(), bytes.end());
}

template <typename T>
T BinaryUtils::read(const vector<byte>& buf, size_t& idx) {
    array<byte, sizeof(T)> bytes;
    copy_n(&buf[idx], sizeof(T), bytes.begin());
    idx += sizeof(T);
    return bit_cast<T>(bytes);
}

template <typename T>
void BinaryUtils::appendSpan(vector<byte>& buf, span<const T> v) {
    append<int>(buf, static_cast<int>(v.size()));
    for (const T& elem : v) { append<T>(buf, elem); }
}

template <typename T>
void BinaryUtils::appendVec(vector<byte>& buf, const vector<T>& v) {
    appendSpan(buf, span<const T>(v));
}

template <typename T>
vector<T> BinaryUtils::readVec(const vector<byte>& buf, size_t& idx) {
    int n = read<int>(buf, idx);
    vector<T> v(n);
    for (int i = 0; i < n; i++) { v[i] = read<T>(buf, idx); }
    return v;
}

template <size_t N>
uint64_t BinaryUtils::uintFromBytes(uint8_t const* p) noexcept {
    static_assert(N > 0 && N <= 8);
    uint64_t v = 0;
    for (size_t i = 0; i < N; ++i) {
        v |= static_cast<uint64_t>(p[i]) << (8 * i);
    }
    return v;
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
