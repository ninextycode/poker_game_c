#pragma once

#include "game_model/hand_data/bet_type.h"


class HandData;

/**
 * BetValidator validates and categorizes player betting actions.
 * 
 * This class is responsible for:
 * - Validating that bet amounts are legal (minimum raises, proper call amounts)
 * - Determining the type of bet (CHECK, CALL, BET, RAISE, ALL-IN variants, FOLD)
 * - Tracking the current amount needed to call (to_call)
 * - Tracking the minimum raise amount (min_raise_to)
 * - Handling blind posting validation and state
 * - Managing bet validation state across different betting rounds
 * 
 * It ensures that all betting actions follow poker rules and converts
 * raw bet amounts into categorized BetType enums for game logic.
 */
class BetValidator {
    friend class HandData;
    
public:
    BetValidator(HandData* hand_data);
    ~BetValidator();

    BetType collectBet(int amount);
    bool validateBetValue(int total_round_bet, bool is_allin = false);
    void updateExpectedBetValues(int new_total_round_bet);

    int getValueToCall() const;
    int getMinRaiseTo() const;
    
    void advanceToNextStage();

    bool needSmallBlind() const;
    bool needBigBlind() const;
private:
    HandData* hand_data_;

    int to_call_;
    int min_raise_to_;

    bool need_small_blind_;
    bool need_big_blind_;
};
