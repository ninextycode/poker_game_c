#include "game_model/pybind/PyObserver.h"



void PyObserver::onGameStart(
    const vector<string>& player_names,
    const vector<int>& player_stacks
) {
    PYBIND11_OVERRIDE_PURE(
        void,
        IObserver,
        onGameStart,
        player_names,
        player_stacks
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

void PyObserver::onPreflopEnd() {
    PYBIND11_OVERRIDE_PURE(
        void,
        IObserver,
        onPreflopEnd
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

void PyObserver::onFlopEnd() {
    PYBIND11_OVERRIDE_PURE(
        void,
        IObserver,
        onFlopEnd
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

void PyObserver::onTurnEnd() {
    PYBIND11_OVERRIDE_PURE(
        void,
        IObserver,
        onTurnEnd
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

void PyObserver::onRiverEnd() {
    PYBIND11_OVERRIDE_PURE(
        void,
        IObserver,
        onRiverEnd
    );
}

void PyObserver::onShowdown() {
    PYBIND11_OVERRIDE_PURE(
        void,
        IObserver,
        onShowdown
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
    const string& player_name
) {
    PYBIND11_OVERRIDE_PURE(
        void,
        IObserver,
        onPlayerBetTurn,
        player_name
    );
}

void PyObserver::onPlayerBetAccepted(
    const string& player_name,
    BetType bet_type,
    int amount,
    int new_stack
) {
    PYBIND11_OVERRIDE_PURE(
        void,
        IObserver,
        onPlayerBetAccepted,
        player_name,
        bet_type,
        amount,
        new_stack
    );
}