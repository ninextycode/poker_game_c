#include "solver/straregy_key/action_key_registry.h"
#include "solver/hollow_node/hollow_round_node.h"

#include <stdexcept>
#include <string>

uint32_t ActionKeyRegistry::getOrAddActionKeyId(
    const ActionHistoryKey& key,
    size_t n_children,
    Stage current_stage,
    int current_player
) {
    auto it = action_key_ids_.find(key);
    if (it != action_key_ids_.end()) {
        return it->second;
    }

    uint32_t id = uint32_t(action_keys_.size());
    action_keys_.push_back(key);
    n_children_.push_back(n_children);
    current_stages_.push_back(current_stage);
    current_players_.push_back(current_player);
    action_key_ids_.emplace(action_keys_.back(), id);
    return id;
}

void ActionKeyRegistry::throwInvalidId(const char* where) {
    throw out_of_range(string(where) + ": invalid action id");
}

uint32_t ActionKeyRegistry::getActionKeyId(const ActionHistoryKey& key) const {
    auto it = action_key_ids_.find(key);
    if (it == action_key_ids_.end()) {
        throw invalid_argument("ActionKeyRegistry::getActionKeyId: unknown action key");
    }
    return it->second;
}

ActionKeyRegistry ActionKeyRegistry::traverseTreeAssignIds(HollowActionNode& root) {
    ActionKeyRegistry registry;
    vector<HollowActionNode*> stack;
    stack.push_back(&root);

    while (!stack.empty()) {
        HollowActionNode* node = stack.back();
        stack.pop_back();

        uint32_t id = registry.getOrAddActionKeyId(
            node->getActionKey(),
            node->getNChildren(),
            node->getCurrentStage(),
            node->getCurrentPlayer()
        );
        node->setActionKeyId(id);

        for (const shared_ptr<HollowRoundNode>& child : node->getChildren()) {
            if (!child->isTerminal()) {
                stack.push_back(static_cast<HollowActionNode*>(child.get()));
            }
        }
    }

    return registry;
}
