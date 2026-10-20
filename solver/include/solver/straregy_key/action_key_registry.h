#pragma once

#include "gtl/phmap.hpp"
#include "hand_data/stage.h"
#include "solver/straregy_key/action_history_key.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <iosfwd>
#include <limits>
#include <vector>

using namespace std;

class HollowActionNode;

class ActionKeyRegistry {
public:
    inline static constexpr uint32_t INVALID_ID = std::numeric_limits<uint32_t>::max();

    ActionKeyRegistry() = default;

    // stage and player are those of the node acting after the history
    uint32_t getOrAddActionKeyId(
        const ActionHistoryKey& key,
        size_t n_children,
        Stage current_stage,
        int current_player
    );
    uint32_t getActionKeyId(const ActionHistoryKey& key) const;

    // throw on an invalid id
    const ActionHistoryKey& getActionHistoryKey(uint32_t id) const {
        checkId(id, "ActionKeyRegistry::getActionHistoryKey");
        return action_keys_[id];
    }
    size_t getNChildren(uint32_t id) const {
        checkId(id, "ActionKeyRegistry::getNChildren");
        return n_children_[id];
    }
    int getCurrentPlayer(uint32_t id) const {
        checkId(id, "ActionKeyRegistry::getCurrentPlayer");
        return current_players_[id];
    }
    Stage getCurrentStage(uint32_t id) const {
        checkId(id, "ActionKeyRegistry::getCurrentStage");
        return current_stages_[id];
    }

    size_t size() const { return action_keys_.size(); }

    static ActionKeyRegistry traverseTreeAssignIds(HollowActionNode& root);

    // stamps the ids of this registry onto the tree nodes
    void assignExistingIdsToTree(HollowActionNode& root) const;

    // Format
    // magic (8 bytes)
    // serialisation_version
    // size
    // All entries in the order of their ids
    //   ActionKey0, n_children, current_stage, current_player (id 0)
    //   ActionKey1, n_children, current_stage, current_player (id 1)
    //   ...
    //   ActionKeyN, n_children, current_stage, current_player
    // The file holds exactly one registry, trailing bytes are rejected
    void serialize(const filesystem::path& path) const;
    static ActionKeyRegistry deserialize(const filesystem::path& path);
    // same payload on an open stream
    void serialize(ostream& out) const;
    static ActionKeyRegistry deserialize(istream& in);

    bool operator==(const ActionKeyRegistry& other) const;

private:
    void checkId(uint32_t id, const char* where) const {
        if (id >= action_keys_.size()) [[unlikely]] {
            throwInvalidId(where);
        }
    }
    // kept out of line so the cold throw path does not bloat the inlined getters
    [[noreturn]] static void throwInvalidId(const char* where);

    gtl::flat_hash_map<ActionHistoryKey, uint32_t> action_key_ids_;
    // indexed by id
    vector<ActionHistoryKey> action_keys_;
    vector<size_t> n_children_;
    vector<Stage> current_stages_;
    vector<int> current_players_;
};
