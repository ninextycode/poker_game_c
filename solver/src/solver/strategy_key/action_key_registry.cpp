#include "solver/straregy_key/action_key_registry.h"
#include "solver/hollow_node/hollow_round_node.h"

#include <stdexcept>

ActionId ActionKeyRegistry::getOrAddActionId(const ActionHistoryKey& key) {
    auto it = action_ids_.find(key);
    if (it != action_ids_.end()) {
        return it->second;
    }

    ActionId id = ActionId(action_keys_.size());
    action_keys_.push_back(key);
    action_ids_.emplace(action_keys_.back(), id);
    return id;
}

ActionId ActionKeyRegistry::getActionId(const ActionHistoryKey& key) const {
    auto it = action_ids_.find(key);
    if (it == action_ids_.end()) {
        throw invalid_argument("ActionKeyRegistry::idFor: unknown action key");
    }
    return it->second;
}

const ActionHistoryKey& ActionKeyRegistry::getActionHistoryKey(ActionId id) const {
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

        ActionId id = registry.getOrAddActionId(node->getActionKey());
        node->setActionId(id);

        for (const shared_ptr<HollowRoundNode>& child : node->getChildren()) {
            if (!child->isTerminal()) {
                stack.push_back(static_cast<HollowActionNode*>(child.get()));
            }
        }
    }

    return registry;
}
