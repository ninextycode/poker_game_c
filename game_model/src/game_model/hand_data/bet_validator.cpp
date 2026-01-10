#include "game_model/hand_data/bet_validator.h"
#include "game_model/hand_data/hand_data.h"
#include <stdexcept>


BetValidator::BetValidator(
    HandData* hand_data_
) :
    hand_data_(hand_data_),
    to_call_(0), 
    min_raise_to_(hand_data_->big_blind_),
    need_small_blind_(true),
    need_big_blind_(true)
{    
    // pre-flop round, take blinds into account
    to_call_ = hand_data_->big_blind_;
    min_raise_to_ = 2 * hand_data_->big_blind_;
}


BetValidator::~BetValidator() {}


BetType BetValidator::collectBet(int amount) {
    BetType bet_type = WRONG_STATE;

    if (hand_data_->handFinished()) {
        return bet_type;
    }

    int player_idx = hand_data_->getCurrentPlayerIdx();
    if (player_idx < 0 || hand_data_->players_[player_idx].folded) {
        return bet_type;
    }

    if (amount > hand_data_->players_[player_idx].stack) {
        return WRONG_VALUE;
    }

    if (amount < 0) {
        bet_type = FOLD;
        return bet_type;
    }

    int potential_total_round_bet =\
        hand_data_->getCurrentStageBet(player_idx) + amount;
    bool is_allin = amount == hand_data_->players_[player_idx].stack;
    bool is_check_or_call = potential_total_round_bet <= to_call_;
    bool is_initial_stage_bet = to_call_ == 0 && amount > 0;

    bool valid_value = validateBetValue(potential_total_round_bet, is_allin);
    
    if (!valid_value) {
        return WRONG_VALUE;
    }

    updateExpectedBetValues(potential_total_round_bet);

    if (is_allin) {
        if (need_small_blind_) {
            bet_type = SMALL_BLIND_ALLIN;
        } else if (need_big_blind_) {
            bet_type = BIG_BLIND_ALLIN;
        } else if (is_check_or_call) {
            bet_type = ALLIN_CALL;
        } else if (is_initial_stage_bet) {
            bet_type = ALLIN_BET;
        } else {
            bet_type = ALLIN_RAISE;
        }

    } else {

        if (need_small_blind_) {
            bet_type = SMALL_BLIND;
        } else if (need_big_blind_) {
            bet_type = BIG_BLIND;
        } else if (is_check_or_call) {
            bet_type = (amount == 0) ? CHECK : CALL;
        } else if (is_initial_stage_bet) {
            bet_type = BET;
        } else {
            bet_type = RAISE;
        }
    }

    if (need_small_blind_) {
        need_small_blind_ = false;
    } else if (need_big_blind_) {
        need_big_blind_ = false;
    }

    return bet_type;
}


bool BetValidator::validateBetValue(int total_round_bet, bool is_allin) {
    if (need_small_blind_) {
        if (!(total_round_bet == hand_data_->small_blind_ || is_allin)) { 
            return false; 
        }

    } else if (need_big_blind_) {
        if (!(total_round_bet == hand_data_->big_blind_ || is_allin)) {
            return false; 
        }   

    } else if (!is_allin) {  
        if (total_round_bet < to_call_) {
            // improper call - too little, has to go all-in
            return false;
        } else if (total_round_bet > to_call_ && total_round_bet < min_raise_to_) {
            // improper raise
            return false;
        }

    }

    return true;
}


void BetValidator::updateExpectedBetValues(int new_total_round_bet) {
    if (new_total_round_bet > to_call_) {
        // The minimum raise is calculated as:
        // - Current call amount (value 1)
        // - Plus the previous raise amount (value 2)
        // When going all-in with less than minimum raise:
        // - The call amount increases to the all-in amount
        // - But the previous raise amount stays unchanged - it cannot go lower
        // This preserves minimum "raise by" requirements for future bets
        int effective_raise_by = new_total_round_bet - to_call_;
        int min_raise_by = min_raise_to_ - to_call_;

        // in this formula "amount" is the value (1)
        // the value (2) is the maximum of the two raise_by values, minimum and effective
        // effective_raise_by may be lower than min_raise_by when going all-in
        min_raise_to_ = \
            new_total_round_bet + max(effective_raise_by, min_raise_by);
        to_call_ = new_total_round_bet;
    }
}


int BetValidator::getValueToCall() const {
    return to_call_;
}


int BetValidator::getMinRaiseTo() const {
    return min_raise_to_;
}


void BetValidator::advanceToNextStage() {
    to_call_ = 0;
    min_raise_to_ = 0;
}

bool BetValidator::needSmallBlind() const {
    return need_small_blind_;
}

bool BetValidator::needBigBlind() const {
    return need_big_blind_;
}
