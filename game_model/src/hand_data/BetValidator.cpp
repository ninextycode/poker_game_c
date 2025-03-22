#include "game_model/hand_data/BetValidator.h"
#include "game_model/hand_data/HandData.h"
#include <stdexcept>


BetValidator::BetValidator(
    HandData* hand_data
) :
    hand_data(hand_data),
    to_call(0), 
    min_raise_to(hand_data->big_blind),
    need_small_blind(true),
    need_big_blind(true)
{    
    // pre-flop round, take blinds into account
    to_call = hand_data->big_blind;
    min_raise_to = 2 * hand_data->big_blind;
}


BetValidator::~BetValidator() {}


bool BetValidator::validateBet(int amount, bool is_allin) {
    if (need_small_blind) {
        if (!(amount == hand_data->small_blind || is_allin)) { 
            return false; 
        }

    } else if (need_big_blind) {
        if (!(amount == hand_data->big_blind || is_allin)) {
            return false; 
        }   

    } else if (!is_allin) {  
        if (amount < to_call) {
            // improper call - too little, has to go all-in
            return false;
        } else if (amount > to_call && amount < min_raise_to) {
            // improper raise
            return false;
        }

    }

    return true;
}


bool BetValidator::collectBet(int amount, bool is_allin) {
    if (!validateBet(amount, is_allin)) {
        return false;
    }

    if (need_small_blind) {
        need_small_blind = false;
    } else if (need_big_blind) {
        need_big_blind = false;
    }

    if (amount > to_call) {
        // The minimum raise is calculated as:
        // - Current call amount (value 1)
        // - Plus the previous raise amount (value 2)
        // When going all-in with less than minimum raise:
        // - The call amount increases to the all-in amount
        // - But the previous raise amount stays unchanged - it cannot go lower
        // This preserves minimum "raise by" requirements for future bets
        int effective_raise_by = amount - to_call;
        int min_raise_by = min_raise_to - to_call;

        // in this formula "amount" is the value (1)
        // the value (2) is the maximum of the two raise_by values, minimum and effective
        min_raise_to = amount + max(effective_raise_by, min_raise_by);
        to_call = amount;
    }

    return true;
}


int BetValidator::getValueToCall() {
    return to_call;
}


int BetValidator::getMinRaise() {
    return min_raise_to;
}


void BetValidator::advanceToNextStage() {
    to_call = 0;
    min_raise_to = 0;
}

bool BetValidator::needSmallBlind() {
    return need_small_blind;
}

bool BetValidator::needBigBlind() {
    return need_big_blind;
}
