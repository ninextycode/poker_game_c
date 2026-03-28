#pragma once

#include <algorithm>

#include "solver/binary_utils/binary_utils.h"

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
void BinaryUtils::appendVec(vector<byte>& buf, const vector<T>& v) {
    append<int>(buf, static_cast<int>(v.size()));
    for (const T& elem : v) { append<T>(buf, elem); }
}

template <typename T>
vector<T> BinaryUtils::readVec(const vector<byte>& buf, size_t& idx) {
    int n = read<int>(buf, idx);
    vector<T> v(n);
    for (int i = 0; i < n; i++) { v[i] = read<T>(buf, idx); }
    return v;
}
