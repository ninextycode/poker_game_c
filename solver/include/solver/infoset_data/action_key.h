#pragma once

#include <concepts>
#include "round_view/action_history.h"

using namespace std;


template <typename AK>
concept ActionKey = requires(AK a) {
    requires constructible_from<AK, const AllPlayersRoundActions&>;
    { a.getHash() } -> convertible_to<size_t>;
    requires equality_comparable<AK>;
};
