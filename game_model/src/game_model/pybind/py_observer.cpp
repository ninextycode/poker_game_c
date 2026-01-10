#include "game_model/pybind/py_observer.h"
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>
#include <pybind11/functional.h>
#include <pybind11/iostream.h>



void PyObserver::onGameStart(
    const vector<string>& player_names,
    const vector<int>& player_stacks,
    int small_blind, int big_blind
) {
    PYBIND11_OVERRIDE_PURE(
        void,
        IObserver,
        onGameStart,
        player_names,
        player_stacks,
        small_blind,
        big_blind
    );
}

void PyObserver::onGameEnd(
    const vector<string>& player_names,
    const vector<int>& player_stacks
) {
    PYBIND11_OVERRIDE_PURE(
        void,
        IObserver,
        onGameEnd,
        player_names,
        player_stacks
    );
}

void PyObserver::onHandStart(
    const vector<string>& player_names,
    const vector<int>& player_stacks
) {
    PYBIND11_OVERRIDE_PURE(
        void,
        IObserver,
        onHandStart,
        player_names,
        player_stacks
    );
}

void PyObserver::onHandEnd(
    const vector<string>& names, const vector<int>& stacks, 
    const vector<SPot>& winning_pots
) {
    PYBIND11_OVERRIDE_PURE(
        void,
        IObserver,
        onHandEnd,
        names,
        stacks,
        winning_pots
    );
}

void PyObserver::onPreflopStart() {
    PYBIND11_OVERRIDE_PURE(
        void,
        IObserver,
        onPreflopStart
    );
}

void PyObserver::onPreflopEnd(const vector<SPot>& pots) {
    PYBIND11_OVERRIDE_PURE(
        void,
        IObserver,
        onPreflopEnd,
        pots
    );
}

void PyObserver::onFlopStart(int card1, int card2, int card3) {
    PYBIND11_OVERRIDE_PURE(
        void,
        IObserver,
        onFlopStart,
        card1,
        card2,
        card3
    );
}

void PyObserver::onFlopEnd(const vector<SPot>& pots) {
    PYBIND11_OVERRIDE_PURE(
        void,
        IObserver,
        onFlopEnd,
        pots
    );
}

void PyObserver::onTurnStart(int card) {
    PYBIND11_OVERRIDE_PURE(
        void,
        IObserver,
        onTurnStart,
        card
    );
}

void PyObserver::onTurnEnd(const vector<SPot>& pots) {
    PYBIND11_OVERRIDE_PURE(
        void,
        IObserver,
        onTurnEnd,
        pots
    );
}

void PyObserver::onRiverStart(int card) {
    PYBIND11_OVERRIDE_PURE(
        void,
        IObserver,
        onRiverStart,
        card
    );
}

void PyObserver::onRiverEnd(const vector<SPot>& pots) {
    PYBIND11_OVERRIDE_PURE(
        void,
        IObserver,
        onRiverEnd,
        pots
    );
}

void PyObserver::onShowdown(
    const vector<int>& community_cards,
    const vector<string>& player_names,
    const vector<Hand>& player_hands
) {
    PYBIND11_OVERRIDE_PURE(
        void,
        IObserver,
        onShowdown,
        community_cards,
        player_names,
        player_hands
    );
}

void PyObserver::onPlayerHandDealt(
    const string& player_name,
    const Hand& cards
) {
    PYBIND11_OVERRIDE_PURE(
        void,
        IObserver,
        onPlayerHandDealt,
        player_name,
        cards
    );
}

void PyObserver::onPlayerBetTurn(
    const string& player_name,
    int total_stage_bet, int to_call,
    int min_raise, int player_stack
) {
    PYBIND11_OVERRIDE_PURE(
        void,
        IObserver,
        onPlayerBetTurn,
        player_name,
        total_stage_bet,
        to_call,
        min_raise,
        player_stack
    );
}

void PyObserver::onPlayerBetAccepted(
    const string& player_name,
    BetType bet_type,
    int current_bet, int total_stage_bet,
    int new_stack
) {
    PYBIND11_OVERRIDE_PURE(
        void,
        IObserver,
        onPlayerBetAccepted,
        player_name,
        bet_type,
        current_bet,
        total_stage_bet,
        new_stack
    );
}