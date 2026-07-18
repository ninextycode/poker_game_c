#pragma once

#include "gtl/phmap.hpp"
#include "solver/straregy_key/action_history_key.h"

#include <cstdint>
#include <vector>

using namespace std;

using ActionId = uint32_t;

class HollowActionNode;

class ActionKeyRegistry {
public:
    inline static constexpr ActionId INVALID_ID = std::numeric_limits<ActionId>::max();

    ActionKeyRegistry() = default;

    ActionId getOrAddActionId(const ActionHistoryKey& key);
    ActionId getActionId(const ActionHistoryKey& key) const;

    const ActionHistoryKey& getActionHistoryKey(ActionId id) const;
    size_t size() const { return action_keys_.size(); }

    static ActionKeyRegistry traverseTreeAssignIds(HollowActionNode& root);

private:
    gtl::flat_hash_map<ActionHistoryKey, ActionId> action_ids_;
    vector<ActionHistoryKey> action_keys_;
};
