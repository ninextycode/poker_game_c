#pragma once

#include "gtl/phmap.hpp"
#include "solver/straregy_key/action_history_key.h"

#include <cstdint>
#include <vector>

using namespace std;

using ActionKeyId = uint32_t;

class HollowActionNode;

class ActionKeyRegistry {
public:
    inline static constexpr ActionKeyId INVALID_ID = std::numeric_limits<ActionKeyId>::max();

    ActionKeyRegistry() = default;

    ActionKeyId getOrAddActionKeyId(const ActionHistoryKey& key);
    ActionKeyId getActionKeyId(const ActionHistoryKey& key) const;

    const ActionHistoryKey& getActionHistoryKey(ActionKeyId id) const;
    size_t size() const { return action_keys_.size(); }

    static ActionKeyRegistry traverseTreeAssignIds(HollowActionNode& root);

private:
    gtl::flat_hash_map<ActionHistoryKey, ActionKeyId> action_key_ids_;
    vector<ActionHistoryKey> action_keys_;
};
