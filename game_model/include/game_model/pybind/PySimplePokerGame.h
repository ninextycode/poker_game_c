#ifndef GAME_MODEL_PYBIND_PYSIMPLEPOKERGAME_H
#define GAME_MODEL_PYBIND_PYSIMPLEPOKERGAME_H

#include "game_model/SimplePokerGame.h"

class PySimplePokerGame : public SimplePokerGame {
public:
    using SimplePokerGame::SimplePokerGame;

private:
    void waitForDecisionConditionVariable() override; 
};

#endif // GAME_MODEL_PYBIND_PYSIMPLEPOKERGAME_H