#ifndef GAME_MODEL_BETTYPE_H
#define GAME_MODEL_BETTYPE_H


enum BetType {
    WRONG_STATE = -2,
    WRONG_VALUE = -1,
    FOLD = 0,
    SMALL_BLIND,
    BIG_BLIND,
    CHECK,
    CALL,
    BET,
    RAISE,
    ALLIN_CALL,
    ALLIN_RAISE
};

#endif  // GAME_MODEL_BETTYPE_H