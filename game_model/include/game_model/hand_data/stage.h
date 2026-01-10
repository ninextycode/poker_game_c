#pragma once

#include <string>

using namespace std;

enum Stage {
    PREFLOP = 0,
    FLOP,
    TURN,
    RIVER,
    SHOWDOWN
};

inline string to_string(Stage stage) {
    switch (stage) {
        case PREFLOP: return "PREFLOP";
        case FLOP: return "FLOP";
        case TURN: return "TURN";
        case RIVER: return "RIVER";
        case SHOWDOWN: return "SHOWDOWN";
        default: return "INVALID";
    }
}