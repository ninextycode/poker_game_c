#include "solver/straregy_key/action_key_registry.h"
#include "solver/hollow_node/hollow_round_node.h"

#include <stdexcept>

ActionKeyId ActionKeyRegistry::getOrAddActionKeyId(const ActionHistoryKey& key) {
    auto it = action_key_ids_.find(key);
    if (it != action_key_ids_.end()) {
        return it->second;
    }

    ActionKeyId id = ActionKeyId(action_keys_.size());
    action_keys_.push_back(key);
    action_key_ids_.emplace(action_keys_.back(), id);
    return id;
}

ActionKeyId ActionKeyRegistry::getActionKeyId(const ActionHistoryKey& key) const {
    auto it = action_key_ids_.find(key);
    if (it == action_key_ids_.end()) {
        throw invalid_argument("ActionKeyRegistry::getActionKeyId: unknown action key");
    }
    return it->second;
}

const ActionHistoryKey& ActionKeyRegistry::getActionHistoryKey(ActionKeyId id) const {
    if (id >= action_keys_.size()) {
        throw out_of_range("ActionKeyRegistry::getActionHistoryKey: invalid action id");
    }
    return action_keys_[id];
}

ActionKeyRegistry ActionKeyRegistry::traverseTreeAssignIds(HollowActionNode& root) {
    ActionKeyRegistry registry;
    vector<HollowActionNode*> stack;
    stack.push_back(&root);

    while (!stack.empty()) {
        HollowActionNode* node = stack.back();
        stack.pop_back();

        ActionKeyId id = registry.getOrAddActionKeyId(node->getActionKey());
        node->setActionKeyId(id);

        for (const shared_ptr<HollowRoundNode>& child : node->getChildren()) {
            if (!child->isTerminal()) {
                stack.push_back(static_cast<HollowActionNode*>(child.get()));
            }
        }
    }

    return registry;
}
