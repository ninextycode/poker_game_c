#include "solver/binary_utils.h"
#include "hand_data/stage.h"

void BinaryUtils::appendRoundActions(vector<byte>& buf, const RoundActions& actions) {
    for (int street = PREFLOP; street <= RIVER; street++) {
        appendVec<int>(buf, actions[street]);
    }
}

RoundActions BinaryUtils::readRoundActions(const vector<byte>& buf, size_t& idx) {
    RoundActions actions;
    for (int street = PREFLOP; street <= RIVER; street++) {
        actions[street] = readVec<int>(buf, idx);
    }
    return actions;
}
