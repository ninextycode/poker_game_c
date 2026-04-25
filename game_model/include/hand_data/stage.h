#pragma once

#include <stdexcept>
#include <string>

using namespace std;

enum Stage {
    PREFLOP = 0,
    FLOP,
    TURN,
    RIVER,
    SHOWDOWN
};

constexpr int N_STAGES = 5;

inline constexpr int nCardsOnStage(Stage stage) {
    switch (stage) {
        case PREFLOP: return 0;
        case FLOP: return 3;
        case TURN: return 4;
        case RIVER: return 5;
        case SHOWDOWN: return 5;
        default: throw invalid_argument("nCardsOnStage: invalid stage");
    }
}

inline Stage stageFromNCards(int n_cards) {
    switch (n_cards) {
        case 0: return PREFLOP;
        case 3: return FLOP;
        case 4: return TURN;
        case 5: return RIVER;
        default: throw invalid_argument("stageFromNCards: invalid number of cards");
    }
}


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