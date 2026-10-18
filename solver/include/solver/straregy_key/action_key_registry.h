#pragma once

#include "gtl/phmap.hpp"
#include "hand_data/stage.h"
#include "solver/straregy_key/action_history_key.h"

#include <cstdint>
#include <vector>

using namespace std;

class HollowActionNode;

class ActionKeyRegistry {
public:
    inline static constexpr uint32_t INVALID_ID = std::numeric_limits<uint32_t>::max();

    ActionKeyRegistry() = default;

    uint32_t getOrAddActionKeyId(const ActionHistoryKey& key, size_t n_children);
    uint32_t getActionKeyId(const ActionHistoryKey& key) const;

    const ActionHistoryKey& getActionHistoryKey(uint32_t id) const;

    size_t getNChildren(uint32_t id) const;
    int getCurrentPlayer(uint32_t id) const;
    Stage getCurrentStage(uint32_t id) const;

    size_t size() const;

    static ActionKeyRegistry traverseTreeAssignIds(HollowActionNode& root);

private:
    gtl::flat_hash_map<ActionHistoryKey, uint32_t> action_key_ids_;
    vector<ActionHistoryKey> action_keys_;
    vector<size_t> n_children_;
};
