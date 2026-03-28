#include "solver/infoset_data/hash_action_key.h"
#include "solver/infoset_data/hash_utils.h"
#include "solver/binary_utils/binary_utils.h"

#include <stdexcept>

vector<byte> HashActionKey::serialize() const {
    vector<byte> out;
    BinaryUtils::appendRoundActions(out, action_history_);
    return out;
}

HashActionKey HashActionKey::deserialize(const vector<byte>& bytes) {
    size_t idx = 0;
    RoundActions action_history = BinaryUtils::readRoundActions(bytes, idx);
    if (idx != bytes.size()) {
        throw invalid_argument("HashActionKey::deserialize: trailing bytes");
    }
    return fromRoundActions(action_history);
}

HashActionKey HashActionKey::fromRoundActions(const RoundActions& actions) {
    return HashActionKey(actions);
}

HashActionKey::HashActionKey(
    const RoundActions& actions
) : action_history_(actions) {
}

size_t HashActionKey::getHash() const {
    size_t hash = 0;

    for (const OneStreetActions& street_actions : action_history_) {
        hash = HashUtils::hashCombineWithVector<int>(hash, street_actions);
    }
    return hash;
}

const RoundActions& HashActionKey::getActionHistory() const {
    return action_history_;
}

bool HashActionKey::operator==(const HashActionKey& other) const {
    return action_history_ == other.action_history_;
}
