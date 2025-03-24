#include "game_model/SimplePokerGame.h"
#include "game_model/Card.h"
#include "game_model/GameData.h"
#include "game_model/BetType.h"
#include "game_model/SimpleObserver.h"
#include "game_model/pybind/PyPlayer.h"
#include "game_model/pybind/PyObserver.h"
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>
#include <pybind11/functional.h>
#include <pybind11/iostream.h>


namespace py = pybind11;
using namespace pybind11::literals;


PYBIND11_MODULE(game_model_py, m) {      
    // Define the Signal class
    py::class_<signal<void()>, shared_ptr<signal<void()>>>(
        m, "Signal"
    )
        .def("__call__", static_cast<void (signal<void()>::*)()>(&signal<void()>::operator()));

    // Add aliases for signal types
    m.attr("StopGameSignal") = m.attr("Signal");
    m.attr("LaunchGameSignal") = m.attr("Signal");
    m.attr("StartNextHandSignal") = m.attr("Signal");
          
    py::class_<Hand>(m, "Hand")
        .def("__getitem__", [](const Hand &h, size_t i) { return h[i]; } )
        .def("__setitem__", [](Hand &h, size_t i, int v) { h[i] = v; } );

    py::class_<IPlayer, PyPlayer, shared_ptr<IPlayer>>(m, "IPlayer")
        .def(py::init<>())
        .def("getName", &IPlayer::getName)
        .def("onHandDealt", &IPlayer::onHandDealt)
        .def("onBetTurn", &IPlayer::onBetTurn)
        .def("onIllegalBetOrder", &IPlayer::onIllegalBetOrder)
        .def("onIllegalBetValue", &IPlayer::onIllegalBetValue)
        .def("onBetAccepted", &IPlayer::onBetAccepted)
        .def("onShowdown", &IPlayer::onShowdown)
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

    // Expose SimpleObserver
    py::class_<SimpleObserver, IObserver, shared_ptr<SimpleObserver>>(m, "SimpleObserver")
        .def(py::init<std::ostream&, const std::string&>(),
             py::arg("os") = py::module_::import("sys").attr("stdout"),
             py::arg("prefix") = "[SimpleObserver]: ")
        .def("onGameStart", &SimpleObserver::onGameStart)
        .def("onGameEnd", &SimpleObserver::onGameEnd)
        .def("onHandStart", &SimpleObserver::onHandStart)
        .def("onHandEnd", &SimpleObserver::onHandEnd)
        .def("onPreflopStart", &SimpleObserver::onPreflopStart)
        .def("onPreflopEnd", &SimpleObserver::onPreflopEnd)
        .def("onFlopStart", &SimpleObserver::onFlopStart)
        .def("onFlopEnd", &SimpleObserver::onFlopEnd)
        .def("onTurnStart", &SimpleObserver::onTurnStart)
        .def("onTurnEnd", &SimpleObserver::onTurnEnd)
        .def("onRiverStart", &SimpleObserver::onRiverStart)
        .def("onRiverEnd", &SimpleObserver::onRiverEnd)
        .def("onShowdown", &SimpleObserver::onShowdown)
        .def("onPlayerHandDealt", &SimpleObserver::onPlayerHandDealt)
        .def("onPlayerBetTurn", &SimpleObserver::onPlayerBetTurn)
        .def("onPlayerBetAccepted", &SimpleObserver::onPlayerBetAccepted);

    // Define SPot for use in Python
    py::class_<SPot>(m, "SPot")
        .def(py::init<>())
        .def_readwrite("players", &SPot::players)
        .def_readwrite("amount", &SPot::amount);
        
    // Expose BetType enum
    py::enum_<BetType>(m, "BetType")
        .value("WRONG_STATE", BetType::WRONG_STATE)
        .value("WRONG_VALUE", BetType::WRONG_VALUE)
        .value("FOLD", BetType::FOLD)
        .value("SMALL_BLIND", BetType::SMALL_BLIND)
        .value("BIG_BLIND", BetType::BIG_BLIND)
        .value("SMALL_BLIND_ALLIN", BetType::SMALL_BLIND_ALLIN)
        .value("BIG_BLIND_ALLIN", BetType::BIG_BLIND_ALLIN)
        .value("CHECK", BetType::CHECK)
        .value("CALL", BetType::CALL)
        .value("BET", BetType::BET)
        .value("RAISE", BetType::RAISE)
        .value("ALLIN_CALL", BetType::ALLIN_CALL)
        .value("ALLIN_BET", BetType::ALLIN_BET)
        .value("ALLIN_RAISE", BetType::ALLIN_RAISE)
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
        .def("getStopGameSignal", &SimplePokerGame::getStopGameSignal)
        .def("getNextHandSignal", &SimplePokerGame::getNextHandSignal)
        .def("isGameActive", &SimplePokerGame::isGameActive)
        .def("gameFinished", &SimplePokerGame::gameFinished);
}