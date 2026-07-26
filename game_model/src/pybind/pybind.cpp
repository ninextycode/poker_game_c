#include "pybind/py_simple_poker_game.h"
#include "pybind/py_dealer.h"
#include "hand_data/card.h"
#include "hand_data/hand.h"
#include "s_pot.h"
#include "hand_data/bet_type.h"
#include "simple_observer.h"
#include "pybind/py_player.h"
#include "pybind/py_observer.h"
#include "combination.h"
#include "hand_data/pot.h"
#include "round_view/canonical_form_cards.h"

#include <string>
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>
#include <pybind11/functional.h>
#include <pybind11/iostream.h>


namespace py = pybind11;
using namespace pybind11::literals;




// Custom stream buffer that wraps a Python writable object.
class PyStreamBuf : public std::streambuf {
public:
    // Constructor takes a Python object that must have a write() method.
    PyStreamBuf(py::object py_obj)
        : py_write(py_obj.attr("write"))
    {}

protected:
    // This function is called for each character inserted into the stream.
    int overflow(int c) override {
        if (c != EOF) {
            // Convert the character to a Python string and write it.
            char ch = static_cast<char>(c);
            py_write(py::str(string(1, ch)));
        }
        return c;
    }

    // Write a sequence of characters directly to the Python object.
    std::streamsize xsputn(const char* s, std::streamsize n) override {
        try {
            py_write(std::string(s, n));
        } catch (py::error_already_set &e) {
            return 0;  // On error, report that 0 characters were written.
        }
        return n;
    }

private:
    py::object py_write;
};


// OStreamWrapper extends std::ostream. It takes a Python writable object
// as a constructor argument and sets up the stream buffer to forward writes.
class OStreamWrapper : public std::ostream {
private:
    PyStreamBuf streambuf;  // Our custom stream buffer.
public:
    // Constructor accepts a Python file-like object.
    // We initialize the base std::ostream with a null pointer, then assign our stream buffer.
    OStreamWrapper(py::object py_file)
        : std::ostream(nullptr),
            streambuf(py_file)
    {
        // Set the custom stream buffer as the underlying buffer for std::ostream.
        this->rdbuf(&streambuf);
    }
};


PYBIND11_MODULE(game_model_py, m) {      
    py::class_<OStreamWrapper>(m, "OStreamWrapper")
        .def(py::init<py::object>(), "Initialize with a Python writable object");

    // Define the Signal class
    py::class_<signal<void()>, shared_ptr<signal<void()>>>(
        m, "Signal"
    )
        .def("__call__",
            static_cast<void (signal<void()>::*)()>(&signal<void()>::operator())
        );

    // Add aliases for signal types
    m.attr("StopGameSignal") = m.attr("Signal");
    m.attr("LaunchGameSignal") = m.attr("Signal");
    m.attr("StartNextHandSignal") = m.attr("Signal");
    
    // Expose Card class
    py::class_<Card>(m, "Card")
        .def(py::init<int>())
        .def(py::init<int, int>())
        .def(py::init<const std::string&>())
        .def("getRank", &Card::getRank)
        .def("getSuit", &Card::getSuit)
        .def("__int__", [](const Card &c) { return static_cast<int>(c); })
        .def("__str__", [](const Card &c) { return static_cast<string>(c); })
        .def_static("cardIndexToString", &Card::cardIndexToString)
        .def_static("cardStringToIndex", &Card::cardStringToIndex);

    py::enum_<CanonicalFormCards::CanonicalFormType>(m, "CanonicalFormType")
        .value("STAGE_DEPENDENT", CanonicalFormCards::CanonicalFormType::STAGE_DEPENDENT)
        .value("STAGE_INDEPENDENT", CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT)
        .export_values();

    py::class_<CanonicalFormCards>(m, "CanonicalFormCards", "Suit-isomorphism canonical forms (round_view).")
        .def_static(
            "cards_to_canonical_form",
            [](const vector<uint8_t>& cards, CanonicalFormCards::CanonicalFormType form_type) {
                const HandAndCommunityCards canon = CanonicalFormCards::cardsToCanonicalForm(
                    span<const uint8_t>(cards), form_type
                );
                return vector<uint8_t>(canon.span().begin(), canon.span().end());
            },
            py::arg("cards"),
            py::arg("canonical_form_type") = CanonicalFormCards::CanonicalFormType::STAGE_DEPENDENT,
            "Single-player packed order: hole0, hole1, then community "
            "for the street (len 2 preflop, 5 flop, 6 turn, 7 river). No opponent cards required."
        );
          
    py::class_<Hand>(m, "Hand");  // expose array of 2 ints under alias "Hand"
        // .def("__getitem__", [](const Hand &h, size_t i) { return h[i]; } )
        // .def("__setitem__", [](Hand &h, size_t i, int v) { h[i] = v; } );
    
    // Expose Pot class
    py::class_<Pot<>>(m, "Pot")
        .def(py::init<>())
        .def(py::init<const vector<int>&, int>())
        .def_readwrite("players", &Pot<>::players)
        .def_readwrite("amount", &Pot<>::amount);
        
    // Define SPot for use in Python
    py::class_<SPot>(m, "SPot")
        .def(py::init<>())
        .def_readwrite("players", &SPot::players)
        .def_readwrite("amount", &SPot::amount);

    // Expose CombinationType enum
    py::enum_<CombinationType>(m, "CombinationType")
        .value("FOLDED", CombinationType::FOLDED)
        .value("HIGH_CARD", CombinationType::HIGH_CARD)
        .value("PAIR", CombinationType::PAIR)
        .value("TWO_PAIR", CombinationType::TWO_PAIR)
        .value("THREE_OF_A_KIND", CombinationType::THREE_OF_A_KIND)
        .value("STRAIGHT", CombinationType::STRAIGHT)
        .value("FLUSH", CombinationType::FLUSH)
        .value("FULL_HOUSE", CombinationType::FULL_HOUSE)
        .value("FOUR_OF_A_KIND", CombinationType::FOUR_OF_A_KIND)
        .value("STRAIGHT_FLUSH", CombinationType::STRAIGHT_FLUSH)
        .value("ROYAL_FLUSH", CombinationType::ROYAL_FLUSH)
        .export_values();
        
    // Expose Combination class
    py::class_<Combination>(m, "Combination")
        .def_static("calculateCombination", &Combination::calculateCombination)
        .def_static("calculateCombinations", &Combination::calculateCombinations)
        .def_static("combinationTypeToString", &Combination::combinationTypeToString)
        .def_static("folded", &Combination::folded)
        .def("getType", &Combination::getType)
        .def("getKickers", &Combination::getKickers, py::return_value_policy::reference_internal)
        .def("__str__", [](const Combination &c) { return static_cast<string>(c); });

    py::class_<IPlayer, PyPlayer, shared_ptr<IPlayer>>(m, "IPlayer")
        .def(py::init<>())
        .def("getName", &IPlayer::getName)
        .def("onGameStart", &IPlayer::onGameStart)
        .def("onGameEnd", &IPlayer::onGameEnd)
        .def("onHandStart", &IPlayer::onHandStart)
        .def("onHandEnd", &IPlayer::onHandEnd)
        .def("onPreflopStart", &IPlayer::onPreflopStart)
        .def("onPreflopEnd", &IPlayer::onPreflopEnd)
        .def("onFlopStart", &IPlayer::onFlopStart)
        .def("onFlopEnd", &IPlayer::onFlopEnd)
        .def("onTurnStart", &IPlayer::onTurnStart)
        .def("onTurnEnd", &IPlayer::onTurnEnd)
        .def("onRiverStart", &IPlayer::onRiverStart)
        .def("onRiverEnd", &IPlayer::onRiverEnd)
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
        .def(py::init<const std::string&>(),
             py::arg("prefix") = "[SimpleObserver]: ")
        .def(py::init<std::ostream*, const std::string&>(),
             py::arg("os"),
             py::arg("prefix"))
        .def(py::init([](OStreamWrapper* wrapper, const std::string& prefix = "[SimpleObserver]: ") {
             return std::make_shared<SimpleObserver>(wrapper, prefix);
         }), py::arg("wrapper"), py::arg("prefix") = "[SimpleObserver]: ")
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
    py::class_<PySimplePokerGame>(m, "SimplePokerGame")
        .def(
            py::init<
                vector<int>,
                vector<shared_ptr<IPlayer>>,
                int, int,
                vector<shared_ptr<IObserver>>,
                shared_ptr<IDealer>
            >(),
            
            py::arg("player_stacks"),
            py::arg("players"),
            py::arg("small_blind"),
            py::arg("big_blind"),
            py::arg("observers") = vector<shared_ptr<IObserver>>(),
            py::arg("dealer") = nullptr,
            py::keep_alive<1, 7>()  // keep the dealer alive while the game is alive
        )
        .def("getLaunchGameSignal", &PySimplePokerGame::getLaunchGameSignal)
        .def("getStopGameSignal", &PySimplePokerGame::getStopGameSignal)
        .def("getNextHandSignal", &PySimplePokerGame::getNextHandSignal)
        .def("isGameActive", &PySimplePokerGame::isGameActive)
        .def("gameFinished", &PySimplePokerGame::gameFinished)
        .def("getNActivePlayers", &PySimplePokerGame::getNActivePlayers)
        .def("getActivePlayerNames", &PySimplePokerGame::getActivePlayerNames)
        .def("getActivePlayerStacks", &PySimplePokerGame::getActivePlayerStacks);


    py::class_<IDealer, PyDealer, shared_ptr<IDealer>>(m, "IDealer")
        .def(py::init<>())
        .def("dealFlop", &IDealer::dealFlop)
        .def("dealTurn", &IDealer::dealTurn)
        .def("dealRiver", &IDealer::dealRiver)
        .def("dealHand", &IDealer::dealHand)
        .def("reset", &IDealer::reset);
}
