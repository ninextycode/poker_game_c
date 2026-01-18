#include "solver/basic_note_bet_size_rules.h"
#include "round_view/round_view.h"
#include <cmath>
#include <stdexcept>
#include <string>

int BasicNoteBetSizeMapper::getBetSize(
    int action_id, const RoundView& round_view
) const {
    switch (round_view.getCurrentStage()) {
    case Stage::PREFLOP:
        return getPreflopBetSize(action_id, round_view);
    case Stage::FLOP:
        return getFlopBetSize(action_id, round_view);
    case Stage::TURN:
        return getTurnBetSize(action_id, round_view);
    case Stage::RIVER:
        return getRiverBetSize(action_id, round_view);
    default:
        throw std::logic_error("Invalid stage for bet sizes");
    }
}

std::vector<int> BasicNoteBetSizeMapper::getLegalActions(const RoundView& round_view) const {
    switch (round_view.getCurrentStage()) {
    case Stage::PREFLOP:
        return getPreflopLegalActions(round_view);
    case Stage::FLOP:
        return getPostflopLegalActions(round_view, flop_bet_sizes_p_pot, flop_raise_size_p_bet);
    case Stage::TURN:
        return getPostflopLegalActions(round_view, turn_bet_sizes_p_pot, turn_raise_size_p_bet);
    case Stage::RIVER:
        return getPostflopLegalActions(round_view, river_bet_sizes_p_pot, river_raise_size_p_bet);
    default:
        throw std::logic_error("Invalid stage for legal actions");
    }
}

int BasicNoteBetSizeMapper::getPreflopBetSize(
    int action_id, const RoundView& round_view
) const {
    if (action_id < CUSTOM_BET_START_ACTION_ID) {
        return getBasicBetSize(action_id, round_view);
    } else {
        int bet_id = action_id - CUSTOM_BET_START_ACTION_ID;
        if (round_view.currentPlayerFacingRaise()) {
            return getCustomRaiseSize(bet_id, round_view, preflop_raise_size_p_bet);
        } else {
            return getPreflopCustomBetSize(bet_id, round_view);
        }
    }
}

std::vector<int> BasicNoteBetSizeMapper::getPreflopLegalActions(
    const RoundView& round_view
) const {
    std::vector<int> legal_actions;
    legal_actions.push_back(CHECK_FOLD_ACTION_ID);
    int to_call = round_view.getCurrentPlayerValueToCall();
    if (to_call != 0) {
        legal_actions.push_back(CALL_ACTION_ID);
    }
    int effective_stack = round_view.getCurrentPlayerEffectiveStack();

    bool call_is_allin = to_call >= effective_stack;
    if (call_is_allin || round_view.onlyCallOrFold()) { return legal_actions; }

    int min_raise = round_view.getCurrentPlayerMinRaisePutIn();
    bool is_raise = round_view.currentPlayerFacingRaise();

    legal_actions.push_back(ALLIN_ACTION_ID);

    bool min_raise_is_allin = min_raise >= effective_stack;
    if (min_raise_is_allin) { return legal_actions; }

    bool min_raise_added = false;
    if (add_min_raise) {
        legal_actions.push_back(MIN_RAISE_ACTION_ID);
        min_raise_added = true;
    }

    int max_n_bets = \
        is_raise ? preflop_raise_size_p_bet.size() : preflop_bet_sizes_bb.size();

    for (int bet_id = 0; bet_id < max_n_bets; bet_id++) {
        int bet_size = getPreflopCustomBetOrRaiseSize(
            bet_id, round_view,
            preflop_bet_sizes_bb,
            preflop_raise_size_p_bet,
            is_raise
        );

        if (sprAllinLimitReached(bet_size, round_view)) {
            break;
        }
        if (bet_size <= min_raise && !min_raise_added) {
            legal_actions.push_back(MIN_RAISE_ACTION_ID);
            min_raise_added = true;
        } else if (bet_size > min_raise) {
            int action_id = CUSTOM_BET_START_ACTION_ID + bet_id;
            legal_actions.push_back(action_id);
        }
    }
    return legal_actions;
}

int BasicNoteBetSizeMapper::getPreflopCustomBetSize(
    int bet_id,
    const RoundView& round_view
) const {
    int total_bet_after_action = int(std::round(preflop_bet_sizes_bb[bet_id] * round_view.getBigBlindValue()));
    int bet_size = total_bet_after_action - round_view.getCurrentPlayerCurrentStageBet();
    return bet_size;
}

int BasicNoteBetSizeMapper::getPreflopCustomBetOrRaiseSize(
    int bet_id,
    const RoundView& round_view,
    const std::vector<double>& bet_sizes_p_pot,
    const std::vector<double>& raise_size_p_bet,
    bool is_raise
) const {
    if (is_raise) {
        return getCustomRaiseSize(bet_id, round_view, raise_size_p_bet);
    } else {
        return getPreflopCustomBetSize(bet_id, round_view);
    }
}

int BasicNoteBetSizeMapper::getFlopBetSize(
    int action_id, const RoundView& round_view
) const {
    return getPostflopBetSize(
        action_id, round_view,
        flop_bet_sizes_p_pot,
        flop_raise_size_p_bet
    );
}

int BasicNoteBetSizeMapper::getTurnBetSize(
    int action_id, const RoundView& round_view
) const {
    return getPostflopBetSize(
        action_id, round_view,
        turn_bet_sizes_p_pot,
        turn_raise_size_p_bet
    );
}

int BasicNoteBetSizeMapper::getRiverBetSize(
    int action_id, const RoundView& round_view
) const {
    return getPostflopBetSize(
        action_id, round_view,
        river_bet_sizes_p_pot,
        river_raise_size_p_bet
    );
}

int BasicNoteBetSizeMapper::getBasicBetSize(
    int action_id,
    const RoundView& round_view
) const {
    int bet_to_call = round_view.getCurrentPlayerValueToCall();
    int effective_stack = round_view.getCurrentPlayerEffectiveStack();
    if (action_id == CHECK_FOLD_ACTION_ID) {
        if (bet_to_call == 0) {
            return 0;
        } else {
            return -1;
        }
    }
    if (action_id == CALL_ACTION_ID) {
        return bet_to_call;
    }
    if (action_id == ALLIN_ACTION_ID) {
        return effective_stack;
    }
    if (action_id == MIN_RAISE_ACTION_ID) {
        return round_view.getCurrentPlayerMinRaisePutIn();
    }
    if (action_id == GEOMETRIC_BET_ACTION_ID) {
        return getGeometricBetSize(round_view);
    }

    throw std::out_of_range("Invalid non-raise bet action id");
}

std::vector<int> BasicNoteBetSizeMapper::getPostflopLegalActions(
    const RoundView& round_view,
    const std::vector<double>& bet_sizes_p_pot,
    const std::vector<double>& raise_size_p_bet
) const {
    std::vector<int> legal_actions;
    legal_actions.push_back(CHECK_FOLD_ACTION_ID);

    int to_call = round_view.getCurrentPlayerValueToCall();
    if (to_call != 0) {
        legal_actions.push_back(CALL_ACTION_ID);
    }

    int effective_stack = round_view.getCurrentPlayerEffectiveStack();
    bool call_is_allin = to_call >= effective_stack;
    if (call_is_allin || round_view.onlyCallOrFold()) { return legal_actions; }

    legal_actions.push_back(ALLIN_ACTION_ID);


    bool is_raise = round_view.currentPlayerFacingRaise();
    int min_raise = round_view.getCurrentPlayerMinRaisePutIn();
    bool min_raise_is_allin = min_raise >= effective_stack;
    if (min_raise_is_allin) { return legal_actions; }

    bool min_raise_added = false;

    if (add_min_raise) {
        legal_actions.push_back(MIN_RAISE_ACTION_ID);
        min_raise_added = true;
    }

    bool geometric_bet_added = false;
    int geometric_bet_size = 0;

    bool try_add_geometric_bet = \
        ((is_raise && add_geometric_raise) || (!is_raise && add_geometric_bet))
        && (round_view.getCurrentStage() == Stage::FLOP
            || round_view.getCurrentStage() == Stage::TURN);

    if (try_add_geometric_bet) {
        geometric_bet_size = getGeometricBetSize(round_view);
    }

    int max_n_bets = is_raise ? raise_size_p_bet.size() : bet_sizes_p_pot.size();

    for (int bet_id = 0; bet_id < max_n_bets; bet_id++) {
        int bet_size = getPostflopCustomBetOrRaiseSize(
            bet_id, round_view,
            bet_sizes_p_pot,
            raise_size_p_bet,
            is_raise
        );

        if (sprAllinLimitReached(bet_size, round_view)) {
            break;
        }

        if (bet_size <= min_raise && !min_raise_added) {
            legal_actions.push_back(MIN_RAISE_ACTION_ID);
            min_raise_added = true;
            if (try_add_geometric_bet && geometric_bet_size <= min_raise) {
                geometric_bet_added = true;
            }

        } else if (bet_size > min_raise) {
            int action_id = CUSTOM_BET_START_ACTION_ID + bet_id;
            legal_actions.push_back(action_id);
            if (try_add_geometric_bet && bet_size == geometric_bet_size) {
                geometric_bet_added = true;
            }
        }
    }

    // the code below handles the geometric bet option
    if (geometric_bet_added) { return legal_actions; }
    if (!try_add_geometric_bet) { return legal_actions; }

    if (geometric_bet_size < min_raise) {
        if (!min_raise_added) {
            int action_id = MIN_RAISE_ACTION_ID;
            legal_actions.push_back(action_id);
        }
        return legal_actions;
    }

    if (sprAllinLimitReached(geometric_bet_size, round_view)) {
        return legal_actions;
    }

    legal_actions.push_back(GEOMETRIC_BET_ACTION_ID);
    return legal_actions;
}


int BasicNoteBetSizeMapper::getPostflopBetSize(
    int action_id,
    const RoundView& round_view,
    const std::vector<double>& bet_sizes_p_pot,
    const std::vector<double>& raise_size_p_bet
) const {
    if (action_id < CUSTOM_BET_START_ACTION_ID) {
        return getBasicBetSize(action_id, round_view);
    } else {
        int bet_id = action_id - CUSTOM_BET_START_ACTION_ID;
        if (round_view.getValueToCall() > 0) {
            return getCustomRaiseSize(
                bet_id, round_view, raise_size_p_bet
            );
        } else {
            return getPostflopCustomBetSize(
                bet_id, round_view, bet_sizes_p_pot
            );
        }
    }
}

int BasicNoteBetSizeMapper::getPostflopCustomBetSize(
    int bet_id,
    const RoundView& round_view,
    const std::vector<double>& bet_sizes_p_pot
) const {
    int pot = round_view.getTotalPot();
    int total_bet_after_action = int(std::round(bet_sizes_p_pot[bet_id] * pot));
    int bet_size = total_bet_after_action - round_view.getCurrentPlayerCurrentStageBet();
    return bet_size;
}

int BasicNoteBetSizeMapper::getPostflopCustomBetOrRaiseSize(
    int bet_id,
    const RoundView& round_view,
    const std::vector<double>& bet_sizes_p_pot,
    const std::vector<double>& raise_size_p_bet,
    bool is_raise
) const {
    if (is_raise) {
        return getCustomRaiseSize(bet_id, round_view, raise_size_p_bet);
    } else {
        return getPostflopCustomBetSize(bet_id, round_view, bet_sizes_p_pot);
    }
}

int BasicNoteBetSizeMapper::getCustomRaiseSize(
    int bet_id,
    const RoundView& round_view,
    const std::vector<double>& raise_size_p_bet
) const {
    int to_call = round_view.getValueToCall();
    int current_stage_bet = round_view.getCurrentPlayerCurrentStageBet();
    int facing_bet = to_call + current_stage_bet;
    int total_bet_after_action = int(std::round(raise_size_p_bet[bet_id] * facing_bet));
    int bet_size = total_bet_after_action - round_view.getCurrentPlayerCurrentStageBet();
    return bet_size;
}

std::vector<int> BasicNoteBetSizeMapper::getFlopLegalActions(
    const RoundView& round_view
) const {
    return getPostflopLegalActions(round_view, flop_bet_sizes_p_pot, flop_raise_size_p_bet);
}

std::vector<int> BasicNoteBetSizeMapper::getTurnLegalActions(
    const RoundView& round_view
) const {
    return getPostflopLegalActions(round_view, turn_bet_sizes_p_pot, turn_raise_size_p_bet);
}

std::vector<int> BasicNoteBetSizeMapper::getRiverLegalActions(
    const RoundView& round_view
) const {
    return getPostflopLegalActions(round_view, river_bet_sizes_p_pot, river_raise_size_p_bet);
}

bool BasicNoteBetSizeMapper::sprAllinLimitReached(
    int bet_size, const RoundView& round_view
) const {
    int effective_stack = round_view.getCurrentPlayerEffectiveStack();
    if (effective_stack <= bet_size) { return true; }
    int pot = round_view.getTotalPot();
    int bet_to_call = round_view.getCurrentPlayerValueToCall();
    int stack_after_bet = effective_stack - bet_size;
    int pot_after_bet_called = pot + bet_size + (bet_size - bet_to_call);
    double spr_after_bet_called = double(stack_after_bet) / pot_after_bet_called;
    return spr_after_bet_called <= min_spr_for_allin;
}

int BasicNoteBetSizeMapper::getGeometricBetSize(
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
        throw std::logic_error(
            std::string("Invalid stage ") + std::to_string(stage) + " for geometric bet sizes"
        );
    }

    double stack = round_view.getCurrentPlayerEffectiveStack();
    double pot = round_view.getTotalPot();
    double to_call = round_view.getCurrentPlayerValueToCall();
    stack = stack - to_call;
    pot = pot + to_call;

    double base = 1.0 + 2.0 * (stack / pot);
    double pot_fraction = (std::pow(base, 1.0 / n_streets_remains) - 1.0) / 2.0;

    int extra_chips_over_call = int(std::round(pot_fraction * pot));
    int bet_size = extra_chips_over_call + to_call;
    return bet_size;
}
