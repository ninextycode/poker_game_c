#pragma once

#include "solver/game_node/action_id_as_chips_rules.h"

using namespace std;

inline ActionIdAsChipsMapper::BetSizeRules makeTwoPlayerPostflopBetRules() {
    ActionIdAsChipsMapper::BetSizeRules rules;
    rules.preflop_bet_sizes_bb = {3.0};
    rules.flop_bet_sizes_p_pot = {0.33, 0.75};
    rules.turn_bet_sizes_p_pot = {0.66, 1.25};
    rules.river_bet_sizes_p_pot = {0.66, 1.25};

    rules.preflop_raise_size_p_bet = {3.0};
    rules.flop_raise_size_p_bet = {3.0};
    rules.turn_raise_size_p_bet = {3.0};
    rules.river_raise_size_p_bet = {3.0};

    rules.epsilon_merge_threshold = 0.1;
    rules.min_spr_for_allin = 0.4;
    rules.add_geometric_bet = true;
    rules.add_geometric_raise = false;
    rules.add_min_raise = false;

    rules.max_preflop_n_bet = 4;
    rules.max_flop_n_raise = 2;
    rules.max_turn_n_raise = 2;
    rules.max_river_n_raise = 2;

    return rules;
}
