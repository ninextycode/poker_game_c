#include "solver/action_id_as_chips_rules.h"
#include "round_view/round_view.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

ActionIdAsChipsMapper::ActionIdAsChipsMapper(const BetSizeRules& bet_size_rules)
 :
    bet_size_rules_(bet_size_rules) 
{
    // sort vectors
    sort(bet_size_rules_.preflop_bet_sizes_bb.begin(), bet_size_rules_.preflop_bet_sizes_bb.end());
    sort(bet_size_rules_.flop_bet_sizes_p_pot.begin(), bet_size_rules_.flop_bet_sizes_p_pot.end());
    sort(bet_size_rules_.turn_bet_sizes_p_pot.begin(), bet_size_rules_.turn_bet_sizes_p_pot.end());
    sort(bet_size_rules_.river_bet_sizes_p_pot.begin(), bet_size_rules_.river_bet_sizes_p_pot.end());
    
    sort(bet_size_rules_.preflop_raise_size_p_bet.begin(), bet_size_rules_.preflop_raise_size_p_bet.end());
    sort(bet_size_rules_.flop_raise_size_p_bet.begin(), bet_size_rules_.flop_raise_size_p_bet.end());
    sort(bet_size_rules_.turn_raise_size_p_bet.begin(), bet_size_rules_.turn_raise_size_p_bet.end());
    sort(bet_size_rules_.river_raise_size_p_bet.begin(), bet_size_rules_.river_raise_size_p_bet.end());
}


int ActionIdAsChipsMapper::getBetSize(
    int action_id, const RoundView& round_view
) const {
    return action_id;
}


vector<int> ActionIdAsChipsMapper::getLegalActions(
    const RoundView& round_view
) const {
    switch (round_view.getCurrentStage()) {
    case Stage::PREFLOP:
        return getPreflopLegalActions(round_view);
    case Stage::FLOP:
        return getFlopLegalActions(round_view);
    case Stage::TURN:
        return getTurnLegalActions(round_view);
    case Stage::RIVER:
        return getRiverLegalActions(round_view);
    default:
        throw logic_error("Invalid stage for legal actions");
    }
}

vector<int> ActionIdAsChipsMapper::getPreflopLegalActions(
    const RoundView& round_view
) const {
    vector<int> legal_actions;

    int to_call = round_view.getCurrentPlayerValueToCall();
    if (to_call != 0) { legal_actions.push_back(-1); }  // fold
    legal_actions.push_back(to_call);

    int effective_stack = round_view.getCurrentPlayerEffectiveStack();
    bool call_is_allin = to_call >= effective_stack;
    if (call_is_allin || round_view.onlyCallOrFold()) { return legal_actions; }

    int min_raise = round_view.getCurrentPlayerMinRaisePutIn();
    bool is_raise = round_view.currentPlayerFacingRaise();

    legal_actions.push_back(effective_stack);

    bool min_raise_is_allin = min_raise >= effective_stack;
    if (min_raise_is_allin) { return legal_actions; }

    bool min_raise_added = false;
    if (bet_size_rules_.add_min_raise) {
        legal_actions.push_back(min_raise);
        min_raise_added = true;
    }

    const vector<double>& bet_sizes_relative = is_raise ? \
        bet_size_rules_.preflop_raise_size_p_bet : bet_size_rules_.preflop_bet_sizes_bb;

    for (double bet_size_relative : bet_sizes_relative) {
        int total_bet_after_action = 0;
        int already_bet = round_view.getCurrentPlayerCurrentStageBet();
        if (is_raise) {
            int facing_bet = to_call + already_bet;
            total_bet_after_action = int(round(bet_size_relative * facing_bet));
        } else {
            int bb_value = round_view.getBigBlindValue();
            total_bet_after_action = int(round(bet_size_relative * bb_value));
        }
        int bet_size = total_bet_after_action - already_bet;

        if (sprAllinLimitReached(bet_size, round_view)) { break; }

        if (bet_size <= min_raise && !min_raise_added) {
            legal_actions.push_back(min_raise);
            min_raise_added = true;
        } else if (bet_size > min_raise) {
            legal_actions.push_back(bet_size);
        }
    }
    return legal_actions;
}

vector<int> ActionIdAsChipsMapper::getPostflopLegalActions(
    const RoundView& round_view,
    const vector<double>& bet_sizes_p_pot,
    const vector<double>& raise_size_p_bet
) const {
    vector<int> legal_actions;

    int to_call = round_view.getCurrentPlayerValueToCall();
    if (to_call != 0) { legal_actions.push_back(-1); }  // fold
    legal_actions.push_back(to_call);
    

    int effective_stack = round_view.getCurrentPlayerEffectiveStack();
    bool call_is_allin = to_call >= effective_stack;
    if (call_is_allin || round_view.onlyCallOrFold()) { return legal_actions; }

    legal_actions.push_back(effective_stack);

    bool is_raise = round_view.currentPlayerFacingRaise();
    int min_raise = round_view.getCurrentPlayerMinRaisePutIn();
    bool min_raise_is_allin = min_raise >= effective_stack;
    if (min_raise_is_allin) { return legal_actions; }

    bool min_raise_added = false;

    if (bet_size_rules_.add_min_raise) {
        legal_actions.push_back(min_raise);
        min_raise_added = true;
    }

    bool geometric_bet_added = false;
    int geometric_bet_size = 0;

    bool correct_stage_for_geometric_bet = \
        round_view.getCurrentStage() == Stage::FLOP
        || round_view.getCurrentStage() == Stage::TURN;
    
    bool try_add_geometric_bet = \
        (
            (is_raise && bet_size_rules_.add_geometric_raise)
            || (!is_raise && bet_size_rules_.add_geometric_bet)
        ) \
        && correct_stage_for_geometric_bet;

    if (try_add_geometric_bet) {
        geometric_bet_size = getGeometricBetSize(round_view);
    }

    const vector<double>& bet_sizes_relative = is_raise ? raise_size_p_bet : bet_sizes_p_pot;
    for (double bet_size_relative : bet_sizes_relative) {
        int total_bet_after_action = 0;
        int already_bet = round_view.getCurrentPlayerCurrentStageBet();
        if (is_raise) {
            int facing_bet = to_call + already_bet;
            total_bet_after_action = int(round(bet_size_relative * facing_bet));
        } else {
            int pot = round_view.getTotalPot();
            total_bet_after_action = int(round(bet_size_relative * pot));
        }
        int bet_size = total_bet_after_action - already_bet;

        if (sprAllinLimitReached(bet_size, round_view)) {
            break;
        }

        if (bet_size <= min_raise && !min_raise_added) {
            legal_actions.push_back(min_raise);
            min_raise_added = true;
            if (try_add_geometric_bet && geometric_bet_size <= min_raise) {
                geometric_bet_added = true;
            }

        } else if (bet_size > min_raise) {
            legal_actions.push_back(bet_size);
            if (try_add_geometric_bet && bet_size == geometric_bet_size) {
                geometric_bet_added = true;
            }
        }
    }

    if (geometric_bet_added) { return legal_actions; }
    if (!try_add_geometric_bet) { return legal_actions; }

    if (geometric_bet_size < min_raise) {
        if (!min_raise_added) {
            legal_actions.push_back(min_raise);
        }
        return legal_actions;
    }

    if (sprAllinLimitReached(geometric_bet_size, round_view)) {
        return legal_actions;
    }

    legal_actions.push_back(geometric_bet_size);
    return legal_actions;
}


vector<int> ActionIdAsChipsMapper::getFlopLegalActions(
    const RoundView& round_view
) const {
    return getPostflopLegalActions(
        round_view, bet_size_rules_.flop_bet_sizes_p_pot, bet_size_rules_.flop_raise_size_p_bet
    );
}

vector<int> ActionIdAsChipsMapper::getTurnLegalActions(
    const RoundView& round_view
) const {
    return getPostflopLegalActions(
        round_view, bet_size_rules_.turn_bet_sizes_p_pot, bet_size_rules_.turn_raise_size_p_bet
    );
}

vector<int> ActionIdAsChipsMapper::getRiverLegalActions(
    const RoundView& round_view
) const {
    return getPostflopLegalActions(
        round_view, bet_size_rules_.river_bet_sizes_p_pot, bet_size_rules_.river_raise_size_p_bet
    );
}

bool ActionIdAsChipsMapper::sprAllinLimitReached(
    int bet_size, const RoundView& round_view
) const {
    // heads-up formula - heuristic to limit close-to-allin bets
    
    int effective_stack = round_view.getCurrentPlayerEffectiveStack();
    if (effective_stack <= bet_size) { return true; }
    int pot = round_view.getTotalPot();
    int bet_to_call = round_view.getCurrentPlayerValueToCall();
    int stack_after_bet = effective_stack - bet_size;
    int pot_after_bet_called = pot + bet_size + (bet_size - bet_to_call);
    double spr_after_bet_called = double(stack_after_bet) / pot_after_bet_called;
    return spr_after_bet_called <= bet_size_rules_.min_spr_for_allin;
}

int ActionIdAsChipsMapper::getGeometricBetSize(
    const RoundView& round_view
) const {
    Stage stage = round_view.getCurrentStage();
    double n_streets_remains = 0;
    switch (stage) {
    case Stage::FLOP:
        n_streets_remains = 3; break;
    case Stage::TURN:
        n_streets_remains = 2; break;
    default:
        throw logic_error(
            string("Invalid stage ") + to_string(stage) + " for geometric bet sizes"
        );
    }

    double stack = round_view.getCurrentPlayerEffectiveStack();
    double pot = round_view.getTotalPot();
    double to_call = round_view.getCurrentPlayerValueToCall();
    stack = stack - to_call;
    pot = pot + to_call;

    double base = 1.0 + 2.0 * (stack / pot);
    double pot_fraction = (pow(base, 1.0 / n_streets_remains) - 1.0) / 2.0;

    int extra_chips_over_call = int(round(pot_fraction * pot));
    int bet_size = extra_chips_over_call + to_call;
    return bet_size;
}
