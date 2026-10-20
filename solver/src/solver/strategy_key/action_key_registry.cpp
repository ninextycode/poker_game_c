#include "solver/straregy_key/action_key_registry.h"
#include "solver/hollow_node/hollow_round_node.h"
#include "solver/serialization/binary_utils.h"

#include <array>
#include <cstdint>
#include <fstream>
#include <istream>
#include <ostream>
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

namespace {

constexpr array<char, 8> kActionKeyRegistryMagic = {
    'A', 'C', 'T', 'K', 'R', 'E', 'G', '1'
};

}  // namespace

void ActionKeyRegistry::serialize(const filesystem::path& path) const {
    ofstream out(path, ios::binary);
    if (!out) {
        throw runtime_error("ActionKeyRegistry::serialize: cannot open " + path.string());
    }

    BinaryUtils::writeMagic8(out, kActionKeyRegistryMagic);
    BinaryUtils::write<uint64_t>(out, uint64_t(action_keys_.size()));

    for (size_t id = 0; id < action_keys_.size(); ++id) {
        BinaryUtils::writeRoundActions(out, action_keys_[id].getActionHistory());
        BinaryUtils::write<uint64_t>(out, uint64_t(n_children_[id]));
        BinaryUtils::write<uint8_t>(out, uint8_t(current_stages_[id]));
        BinaryUtils::write<int32_t>(out, int32_t(current_players_[id]));
    }

    if (!out) {
        throw runtime_error("ActionKeyRegistry::serialize: write failed " + path.string());
    }
}

ActionKeyRegistry ActionKeyRegistry::deserialize(const filesystem::path& path) {
    ifstream in(path, ios::binary);
    if (!in) {
        throw runtime_error("ActionKeyRegistry::deserialize: cannot open " + path.string());
    }
    
    BinaryUtils::readExpectMagic8(
        in, kActionKeyRegistryMagic, "ActionKeyRegistry::deserialize: bad magic"
    );
    uint64_t n_keys = BinaryUtils::read<uint64_t>(in);

    ActionKeyRegistry registry;
    registry.action_keys_.reserve(n_keys);
    registry.n_children_.reserve(n_keys);
    registry.current_stages_.reserve(n_keys);
    registry.current_players_.reserve(n_keys);
    registry.action_key_ids_.reserve(n_keys);

    for (uint64_t expected_id = 0; expected_id < n_keys; ++expected_id) {
        RoundActions history = BinaryUtils::readRoundActions(in);
        uint64_t n_children = BinaryUtils::read<uint64_t>(in);
        Stage stage = Stage(BinaryUtils::read<uint8_t>(in));
        int player = BinaryUtils::read<int32_t>(in);

        // a duplicate key in the payload would return an earlier id
        uint32_t id = registry.getOrAddActionKeyId(
            ActionHistoryKey::fromRoundActions(history), n_children, stage, player
        );
        if (id != expected_id) {
            throw invalid_argument("ActionKeyRegistry::deserialize: duplicate action key");
        }
    }

    BinaryUtils::ensureNoTrailingData(in, "ActionKeyRegistry::deserialize: trailing bytes after payload");
    return registry;
}


bool ActionKeyRegistry::operator==(const ActionKeyRegistry& other) const {
    // the map is derived from action_keys_ - dont use action_key_ids_ in comparison
    return action_keys_ == other.action_keys_
        && n_children_ == other.n_children_
        && current_stages_ == other.current_stages_
        && current_players_ == other.current_players_;
}

ActionKeyRegistry ActionKeyRegistry::traverseTreeAssignIds(
    HollowActionNode& root
) {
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

void ActionKeyRegistry::assignExistingIdsToTree(HollowActionNode& root) const {
    size_t n_visited = 0;
    
    ActionKeyRegistry registry;
    vector<HollowActionNode*> stack;
    stack.push_back(&root);

    while (!stack.empty()) {
        HollowActionNode* node = stack.back();
        stack.pop_back();

        auto it = action_key_ids_.find(node->getActionKey());
        if (it == action_key_ids_.end()) {
            throw invalid_argument(
                "ActionKeyRegistry::assignIdsToTree: tree node action key is not in the registry"
            );
        }

        uint32_t id = it->second;
        if (n_children_[id] != node->getNChildren()
            || current_stages_[id] != node->getCurrentStage()
            || current_players_[id] != node->getCurrentPlayer()) {
            throw invalid_argument(
                "ActionKeyRegistry::assignIdsToTree: tree node disagrees with the registry entry"
            );
        }

        ++n_visited;
        
        for (const shared_ptr<HollowRoundNode>& child : node->getChildren()) {
            if (!child->isTerminal()) {
                stack.push_back(static_cast<HollowActionNode*>(child.get()));
            }
        }
    }

    // every tree node maps to a distinct key, so a full match visits every registry entry
    if (n_visited != action_keys_.size()) {
        throw invalid_argument(
            "ActionKeyRegistry::assignIdsToTree: registry has entries the tree does not reach"
        );
    }
}
