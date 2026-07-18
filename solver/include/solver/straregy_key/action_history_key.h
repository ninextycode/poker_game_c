#pragma once

#include <cstddef>
#include <vector>
#include "round_view/action_history.h"
#include "solver/straregy_key/action_key.h"

using namespace std;

// implements ActionKey concept
class ActionHistoryKey {
public:
    static ActionHistoryKey fromRoundActions(const RoundActions& actions);

    ActionHistoryKey(const RoundActions& actions);
    size_t getHash() const;
    bool operator==(const ActionHistoryKey& other) const;
    const RoundActions& getActionHistory() const;

    vector<byte> serialize() const;
    static ActionHistoryKey deserialize(const vector<byte>& bytes);

private:
    static size_t computeHash(const RoundActions& actions);

    RoundActions action_history_;
    size_t hash_ = 0;
};

static_assert(ActionKey<ActionHistoryKey>, "HashActionKey must implement ActionKey concept");

namespace std {
template <>
struct hash<ActionHistoryKey> {
    size_t operator()(const ActionHistoryKey& key) const noexcept {
        return key.getHash();
    }
};
}  // namespace std
