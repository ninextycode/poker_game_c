#pragma once

#include <concepts>
#include <cstddef>
#include <vector>
#include <cstdint>


using namespace std;


template <typename CK>
concept CardsKey = requires(CK a) {
    requires constructible_from<CK, const vector<uint8_t>&>;
    { a.getHash() } -> convertible_to<size_t>;
    requires equality_comparable<CK>;
};
