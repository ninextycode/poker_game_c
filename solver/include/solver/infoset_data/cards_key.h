#pragma once

#include <concepts>
#include <cstddef>
#include "solver/round_cards.h"


using namespace std;


template <typename CK>
concept CardsKey = requires(CK a) {
    requires constructible_from<CK, const RoundCards&>;
    { a.getHash() } -> convertible_to<size_t>;
    requires equality_comparable<CK>;
};
