#include "game_model/pybind/py_dealer.h"
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>
#include <pybind11/functional.h>
#include <pybind11/iostream.h>


Hand PyDealer::dealHand(const string& player_name) {
    PYBIND11_OVERRIDE_PURE(
        Hand,
        IDealer,
        dealHand,
        player_name
    );
}


flop_cards PyDealer::dealFlop() {
    PYBIND11_OVERRIDE_PURE( 
        flop_cards, 
        IDealer,
        dealFlop
    );
}
 

int PyDealer::dealTurn() {
    PYBIND11_OVERRIDE_PURE(
        int,
        IDealer,
        dealTurn
    );
}


int PyDealer::dealRiver() {
    PYBIND11_OVERRIDE_PURE(
        int,
        IDealer,
        dealRiver
    );
}


void PyDealer::reset() {
    PYBIND11_OVERRIDE_PURE(
        void,
        IDealer,
        reset
    );
}
