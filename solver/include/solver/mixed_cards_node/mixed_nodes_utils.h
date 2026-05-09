#pragma once

#include "hand_data/pot.h"
#include "round_view/action_history.h"

#include <cstdint>
#include <vector>

using namespace std;

namespace mixed_cards {

class MixedNodesUtils {
public:
    MixedNodesUtils() = delete;

    static uint64_t roundActionsHeapBytes(const RoundActions& ra) {
        uint64_t s = 0;
        for (const auto& street : ra) {
            s += static_cast<uint64_t>(street.capacity()) * sizeof(int);
        }
        return s;
    }

    static uint64_t contestedPotsHeapBytes(const vector<Pot<double>>& pots) {
        uint64_t s = static_cast<uint64_t>(pots.capacity()) * sizeof(Pot<double>);
        for (const auto& pot : pots) {
            s += static_cast<uint64_t>(pot.players.capacity()) * sizeof(int);
        }
        return s;
    }
};

}  // namespace mixed_cards
