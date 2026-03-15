#pragma once

#include <vector>

using namespace std;

class InitialStacksStore {
public:
    InitialStacksStore(const vector<int>& initial_stacks);
    ~InitialStacksStore() = default;

    int getNumberOfPlayers() const { return initial_stacks_.size(); }
    const vector<int>& getInitialStacks() const { return initial_stacks_; }

private:
    vector<int> initial_stacks_;
};