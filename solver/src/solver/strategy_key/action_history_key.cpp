#include "solver/straregy_key/action_history_key.h"
#include "solver/straregy_key/hash_utils.h"
#include "solver/serialization/binary_utils.h"

#include <stdexcept>

vector<byte> ActionHistoryKey::serialize() const {
    vector<byte> out;
    BinaryUtils::appendRoundActions(out, action_history_);
    return out;
}

ActionHistoryKey ActionHistoryKey::deserialize(const vector<byte>& bytes) {
    size_t idx = 0;
    RoundActions action_history = BinaryUtils::readRoundActions(bytes, idx);
    if (idx != bytes.size()) {
        throw invalid_argument("HashActionKey::deserialize: trailing bytes");
    }
    return fromRoundActions(action_history);
}

ActionHistoryKey ActionHistoryKey::fromRoundActions(const RoundActions& actions) {
    return ActionHistoryKey(actions);
}

ActionHistoryKey::ActionHistoryKey(
    const RoundActions& actions
) : action_history_(actions),
    hash_(computeHash(actions)) {
}

size_t ActionHistoryKey::computeHash(const RoundActions& actions) {
    size_t hash = 0;

    for (const OneStreetActions& street_actions : actions) {
        hash = HashUtils::hashCombineWithVector<int>(hash, street_actions);
    }
    return hash;
}

size_t ActionHistoryKey::getHash() const {
    return hash_;
}

const RoundActions& ActionHistoryKey::getActionHistory() const {
    return action_history_;
}

bool ActionHistoryKey::operator==(const ActionHistoryKey& other) const {
    return action_history_ == other.action_history_;
}
