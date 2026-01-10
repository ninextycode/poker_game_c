#include "game_model/pybind/py_simple_poker_game.h"
#include <pybind11/pybind11.h>



namespace py = pybind11;

void PySimplePokerGame::waitForDecisionConditionVariable() {
    pybind11::gil_scoped_release release;
    SimplePokerGame::waitForDecisionConditionVariable();
}
