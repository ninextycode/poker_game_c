#include "solver/straregy_key/action_hash_key.h"
#include "solver/straregy_key/hash_utils.h"
#include "solver/serialization/binary_utils.h"

#include <stdexcept>

vector<byte> ActionHashKey::serialize() const {
    vector<byte> out;
    BinaryUtils::appendRoundActions(out, action_history_);
    return out;
}

ActionHashKey ActionHashKey::deserialize(const vector<byte>& bytes) {
    size_t idx = 0;
    RoundActions action_history = BinaryUtils::readRoundActions(bytes, idx);
    if (idx != bytes.size()) {
        throw invalid_argument("HashActionKey::deserialize: trailing bytes");
    }
    return fromRoundActions(action_history);
}

ActionHashKey ActionHashKey::fromRoundActions(const RoundActions& actions) {
    return ActionHashKey(actions);
}

ActionHashKey::ActionHashKey(
    const RoundActions& actions
) : action_history_(actions),
    hash_(computeHash(actions)) {
}

size_t ActionHashKey::computeHash(const RoundActions& actions) {
    size_t hash = 0;

    for (const OneStreetActions& street_actions : actions) {
        hash = HashUtils::hashCombineWithVector<int>(hash, street_actions);
    }
    return hash;
}

size_t ActionHashKey::getHash() const {
    return hash_;
}

const RoundActions& ActionHashKey::getActionHistory() const {
    return action_history_;
}

bool ActionHashKey::operator==(const ActionHashKey& other) const {
    return action_history_ == other.action_history_;
}
