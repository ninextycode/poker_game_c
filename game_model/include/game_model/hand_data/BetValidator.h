#ifndef GAME_MODEL_HAND_DATA_BET_VALIDATOR_H
#define GAME_MODEL_HAND_DATA_BET_VALIDATOR_H

class HandData;

class BetValidator {
public:
    BetValidator(HandData* hand_data);
    ~BetValidator();

    bool collectBet(int amount, bool is_allin = false);
    bool validateBet(int amount, bool is_allin = false);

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