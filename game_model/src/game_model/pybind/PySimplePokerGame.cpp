#include "game_model/pybind/PySimplePokerGame.h"
#include <pybind11/pybind11.h>



namespace py = pybind11;

void PySimplePokerGame::waitForDecisionConditionVariable() {
    pybind11::gil_scoped_release release;
    SimplePokerGame::waitForDecisionConditionVariable();
}