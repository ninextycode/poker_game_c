#pragma once

#include "game_model/simple_poker_game.h"

class PySimplePokerGame : public SimplePokerGame {
public:
    using SimplePokerGame::SimplePokerGame;

private:
    void waitForDecisionConditionVariable() override; 
};
