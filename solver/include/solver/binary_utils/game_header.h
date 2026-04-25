#pragma once

#include "solver/game_node/action_id_as_chips_rules.h"

using namespace std;

struct GameHeader {
    int n_players = 0;
    int starting_stack_bb = 0;
    ActionIdAsChipsMapper::BetSizeRules bet_size_rules;

    bool operator==(const GameHeader& o) const noexcept = default;
};
