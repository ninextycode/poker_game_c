#include "solver/infoset_data/hash_action_key.h"
#include "solver/infoset_data/hash_utils.h"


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
