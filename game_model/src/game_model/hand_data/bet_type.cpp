#include "game_model/hand_data/bet_type.h"
#include <stdexcept>


string betTypeToString(BetType type) {
    switch (type) {
        case WRONG_STATE: return "WRONG_STATE";
        case WRONG_VALUE: return "WRONG_VALUE";
        case FOLD: return "FOLD";
        case SMALL_BLIND: return "SMALL_BLIND";
        case BIG_BLIND: return "BIG_BLIND";
        case SMALL_BLIND_ALLIN: return "SMALL_BLIND_ALLIN";
        case BIG_BLIND_ALLIN: return "BIG_BLIND_ALLIN";
        case CHECK: return "CHECK";
        case CALL: return "CALL";
        case BET: return "BET";
        case RAISE: return "RAISE";
        case ALLIN_CALL: return "ALLIN_CALL";
        case ALLIN_BET: return "ALLIN_BET";
        case ALLIN_RAISE: return "ALLIN_RAISE";
        default: throw invalid_argument("Invalid BetType " + to_string(type));
    }
}