#ifndef GAME_MODEL_HAND_DATA_BETTYPE_H
#define GAME_MODEL_HAND_DATA_BETTYPE_H


#include <string>

using namespace std;


enum BetType {
    WRONG_STATE = -2,
    WRONG_VALUE = -1,
    FOLD = 0,
    SMALL_BLIND,
    BIG_BLIND,
    SMALL_BLIND_ALLIN,
    BIG_BLIND_ALLIN,
    CHECK,
    CALL,
    BET,
    RAISE,
    ALLIN_CALL,
    ALLIN_BET,
    ALLIN_RAISE
};

string betTypeToString(BetType type);


#endif  // GAME_MODEL_HAND_DATA_BETTYPE_H