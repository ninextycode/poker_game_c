#pragma once

#include "round_view/action_history.h"
#include "solver/infoset_data/action_key.h"

using namespace std;

// implements ActionKey concept
class HashActionKey {
public:
    HashActionKey(const RoundActions& actions);
    size_t getHash() const;
    bool operator==(const HashActionKey& other) const;
    const RoundActions& getActionHistory() const;
private:
    RoundActions action_history_;
};

static_assert(ActionKey<HashActionKey>, "HashActionKey must implement ActionKey concept");
