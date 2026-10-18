#include "solver/straregy_key/action_key_registry.h"
#include "solver/hollow_node/hollow_round_node.h"

#include <stdexcept>

uint32_t ActionKeyRegistry::getOrAdduint32_t(const ActionHistoryKey& key, size_t n_children) {
    auto it = action_key_ids_.find(key);
    if (it != action_key_ids_.end()) {
        return it->second;
    }

    uint32_t id = uint32_t(action_keys_.size());
    action_keys_.push_back(key);
    n_children_.push_back(n_children);
    action_key_ids_.emplace(action_keys_.back(), id);
    return id;
}

uint32_t ActionKeyRegistry::getActionKeyId(const ActionHistoryKey& key) const {
    auto it = action_key_ids_.find(key);
    if (it == action_key_ids_.end()) {
        throw invalid_argument("ActionKeyRegistry::getActionKeyId: unknown action key");
    }
    return it->second;
}

const ActionHistoryKey& ActionKeyRegistry::getActionHistoryKey(uint32_t id) const {
    if (id >= action_keys_.size()) {
        throw out_of_range("ActionKeyRegistry::getActionHistoryKey: invalid action id");
    }
    return action_keys_[id];
}

size_t ActionKeyRegistry::getNChildren(uint32_t id) const {
    return n_children_[id];
}

size_t ActionKeyRegistry::size() const {
    return action_keys_.size();
}

ActionKeyRegistry ActionKeyRegistry::traverseTreeAssignIds(HollowActionNode& root) {
    ActionKeyRegistry registry;
    vector<HollowActionNode*> stack;
    stack.push_back(&root);

    while (!stack.empty()) {
        HollowActionNode* node = stack.back();
        stack.pop_back();

        uint32_t id = registry.getOrAdduint32_t(node->getActionKey(), node->getNChildren());
        node->setActionKeyId(id);

        for (const shared_ptr<HollowRoundNode>& child : node->getChildren()) {
            if (!child->isTerminal()) {
                stack.push_back(static_cast<HollowActionNode*>(child.get()));
            }
        }
    }

    return registry;
}
