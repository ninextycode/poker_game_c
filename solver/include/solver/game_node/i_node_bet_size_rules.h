#pragma once

#include <memory>
#include <vector>

using namespace std;

class ActionIdAsChipsMapper;

class CheckDuplicateActions {
public:
    static bool noDuplicateActions(
        double starting_stack, int n_players,
        shared_ptr<ActionIdAsChipsMapper> bet_size_rules
    );
};
