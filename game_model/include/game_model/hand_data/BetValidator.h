#ifndef GAME_MODEL_HAND_DATA_BET_VALIDATOR_H
#define GAME_MODEL_HAND_DATA_BET_VALIDATOR_H

#include "game_model/hand_data/BetType.h"


class HandData;

class BetValidator {
public:
    BetValidator(HandData* hand_data);
    ~BetValidator();

    BetType collectBet(int amount);
    bool validateBetValue(int total_round_bet, bool is_allin = false);
    void updateExpectedBetValues(int new_total_round_bet);

    int getValueToCall();
    int getMinRaise();
    
    void advanceToNextStage();

    bool needSmallBlind();
    bool needBigBlind();
private:
    HandData* hand_data;

    int to_call;
    int min_raise_to;

    bool need_small_blind;
    bool need_big_blind;
};


#endif  // GAME_MODEL_HAND_DATA_BET_VALIDATOR_H