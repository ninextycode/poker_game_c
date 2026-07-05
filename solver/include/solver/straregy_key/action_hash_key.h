#pragma once

#include <cstddef>
#include <vector>
#include "round_view/action_history.h"
#include "solver/straregy_key/action_key.h"

using namespace std;

// implements ActionKey concept
class ActionHashKey {
public:
    static ActionHashKey fromRoundActions(const RoundActions& actions);

    ActionHashKey(const RoundActions& actions);
    size_t getHash() const;
    bool operator==(const ActionHashKey& other) const;
    const RoundActions& getActionHistory() const;

    vector<byte> serialize() const;
    static ActionHashKey deserialize(const vector<byte>& bytes);

private:
    static size_t computeHash(const RoundActions& actions);

    RoundActions action_history_;
    size_t hash_ = 0;
};

static_assert(ActionKey<ActionHashKey>, "HashActionKey must implement ActionKey concept");
