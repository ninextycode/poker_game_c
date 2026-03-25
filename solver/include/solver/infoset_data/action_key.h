#pragma once

#include <concepts>
#include <cstddef>
#include <utility>
#include <vector>
#include "round_view/action_history.h"

using namespace std;


template <typename AK>
concept ActionKey = requires(AK a, const vector<byte>& bytes) {
    { AK::fromRoundActions(declval<const RoundActions&>()) } -> same_as<AK>;
    { a.getHash() } -> convertible_to<size_t>;
    { a.serialize() } -> same_as<vector<byte>>;
    { AK::deserialize(bytes) } -> same_as<AK>;
    requires equality_comparable<AK>;
};
