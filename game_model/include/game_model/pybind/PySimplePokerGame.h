#pragma once

#include "game_model/SimplePokerGame.h"

class PySimplePokerGame : public SimplePokerGame {
public:
    using SimplePokerGame::SimplePokerGame;

private:
    void waitForDecisionConditionVariable() override; 
};
