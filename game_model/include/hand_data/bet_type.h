#pragma once

#include <string>

using namespace std;


enum BetType {
    WRONG_STATE = -2,
    WRONG_VALUE = -1,
    FOLD = 0,
    SMALL_BLIND,    // 1
    BIG_BLIND,  // 2
    SMALL_BLIND_ALLIN,  // 3
    BIG_BLIND_ALLIN,    // 4
    CHECK,  // 5
    CALL,   // 6
    BET,    // 7
    RAISE,  // 8
    ALLIN_CALL, // 9
    ALLIN_BET,  // 10
    ALLIN_RAISE // 11
};

inline bool isAllin(BetType bet_type) {
    return \
        bet_type == SMALL_BLIND_ALLIN || \
        bet_type == BIG_BLIND_ALLIN || \
        bet_type == ALLIN_CALL || \
        bet_type == ALLIN_BET || \
        bet_type == ALLIN_RAISE;
};

inline bool isSmallBlind(BetType bet_type) {
    return bet_type == SMALL_BLIND || bet_type == SMALL_BLIND_ALLIN;
}

inline bool isBigBlind(BetType bet_type) {
    return bet_type == BIG_BLIND || bet_type == BIG_BLIND_ALLIN;
}

inline bool isBlind(BetType bet_type) {
    return isSmallBlind(bet_type) || isBigBlind(bet_type);
}

string betTypeToString(BetType type);
