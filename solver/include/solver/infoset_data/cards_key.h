#pragma once

#include <concepts>
#include <cstddef>
#include <vector>

using namespace std;


template <typename CK>
concept CardsKey = requires(CK a, const vector<byte>& bytes) {
    { a.getHash() } -> convertible_to<size_t>;
    { a.serialize() } -> same_as<vector<byte>>;
    { CK::deserialize(bytes) } -> same_as<CK>;
    requires equality_comparable<CK>;
};
