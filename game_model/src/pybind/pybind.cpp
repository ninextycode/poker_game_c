#include "game_model/SimplePokerGame.h"
#include "game_model/Card.h"
#include "game_model/GameData.h"
#include "game_model/BetType.h"
#include "game_model/pybind/PyPlayer.h"
#include "game_model/pybind/PyObserver.h"
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>
#include <pybind11/functional.h>
#include <pybind11/stl.h>

namespace py = pybind11;
using namespace pybind11::literals;


PYBIND11_MODULE(game_model_py, m) {    
    // Expose signal types for control flow
    py::class_<LaunchGameSignal, shared_ptr<LaunchGameSignal>>(
        m, "LaunchGameSignal"
    )
        .def("__call__", static_cast<void (LaunchGameSignal::*)()>(&LaunchGameSignal::operator()));
          
    py::class_<Hand>(m, "Hand")
        .def("__getitem__", [](const Hand &h, size_t i) {
            if (i >= 2) throw py::index_error();
            return h[i];
        })
        .def("__setitem__", [](Hand &h, size_t i, int v) {
            if (i >= 2) throw py::index_error();
            h[i] = v;
        });

    py::class_<IPlayer, PyPlayer, shared_ptr<IPlayer>>(m, "IPlayer")
        .def(py::init<>())
        .def("getName", &IPlayer::getName)
        .def("onHandDealt", &IPlayer::onHandDealt)
        .def("onBetTurn", &IPlayer::onBetTurn)
        .def("onIllegalBetOrder", &IPlayer::onIllegalBetOrder)
        .def("onIllegalBetValue", &IPlayer::onIllegalBetValue)
        .def("onBetAccepted", &IPlayer::onBetAccepted)
        .def("makeBetAttempt", &IPlayer::makeBetAttempt);

    py::class_<IObserver, PyObserver, shared_ptr<IObserver>>(m, "IObserver")
        .def(py::init<>())
        .def("onGameStart", &IObserver::onGameStart)
        .def("onGameEnd", &IObserver::onGameEnd)
        .def("onHandStart", &IObserver::onHandStart)
        .def("onHandEnd", &IObserver::onHandEnd)
        .def("onPreflopStart", &IObserver::onPreflopStart)
        .def("onPreflopEnd", &IObserver::onPreflopEnd)
        .def("onFlopStart", &IObserver::onFlopStart)
        .def("onFlopEnd", &IObserver::onFlopEnd)
        .def("onTurnStart", &IObserver::onTurnStart)
        .def("onTurnEnd", &IObserver::onTurnEnd)
        .def("onRiverStart", &IObserver::onRiverStart)
        .def("onRiverEnd", &IObserver::onRiverEnd)
        .def("onShowdown", &IObserver::onShowdown)
        .def("onPlayerHandDealt", &IObserver::onPlayerHandDealt)
        .def("onPlayerBetTurn", &IObserver::onPlayerBetTurn)
        .def("onPlayerBetAccepted", &IObserver::onPlayerBetAccepted);

    // Define SPot for use in Python
    py::class_<SPot>(m, "SPot")
        .def(py::init<>())
        .def_readwrite("players", &SPot::players)
        .def_readwrite("amount", &SPot::amount);
        
    // Expose BetType enum
    py::enum_<BetType>(m, "BetType")
        .value("SMALL_BLIND", SMALL_BLIND)
        .value("BIG_BLIND", BIG_BLIND)
        .value("CALL", CALL)
        .value("CHECK", CHECK)
        .value("RAISE", RAISE)
        .value("BET", BET)
        .value("FOLD", FOLD)
        .value("ALLIN_CALL", ALLIN_CALL)
        .value("ALLIN_RAISE", ALLIN_RAISE)
        .value("WRONG_VALUE", WRONG_VALUE)
        .value("WRONG_STATE", WRONG_STATE)
        .export_values();


    // Expose SimplePokerGame
    py::class_<SimplePokerGame>(m, "SimplePokerGame")
        .def(py::init<vector<int>, vector<shared_ptr<IPlayer>>, int, int, vector<shared_ptr<IObserver>>>(),
             py::arg("player_stacks"),
             py::arg("players"),
             py::arg("small_blind"),
             py::arg("big_blind"),
             py::arg("observers") = vector<shared_ptr<IObserver>>())
        .def("getLaunchGameSignal", &SimplePokerGame::getLaunchGameSignal)
        //.def("getStopGameSignal", &SimplePokerGame::getStopGameSignal)
        //.def("getAdvanceToNextHandSignal", &SimplePokerGame::getAdvanceToNextHandSignal)
        .def("isGameActive", &SimplePokerGame::isGameActive);

}