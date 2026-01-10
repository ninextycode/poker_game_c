#include "game_model/pybind/py_player.h"
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>
#include <pybind11/functional.h>
#include <pybind11/iostream.h>


const std::string& PyPlayer::getName() {
    PYBIND11_OVERRIDE_PURE(
        const std::string&,  // Return type
        IPlayer,             // Parent class
        getName             // Function name
    );
}


void PyPlayer::onHandStart(
    const std::vector<std::string>& player_names, const std::vector<int>& player_stacks
) {
    PYBIND11_OVERRIDE_PURE(
        void,
        IPlayer,
        onHandStart,
        player_names,
        player_stacks
    );
}

void PyPlayer::onHandEnd(
    const std::vector<std::string>& names, const std::vector<int>& stacks, const std::vector<SPot>& winning_pots
) {
    PYBIND11_OVERRIDE_PURE(
        void,
        IPlayer,
        onHandEnd,
        names,
        stacks,
        winning_pots
    );
}

void PyPlayer::onHandDealt(const Hand& cards) {
    PYBIND11_OVERRIDE_PURE(
        void,               // Return type
        IPlayer,             // Parent class
        onHandDealt,        // Function name
        cards               // Arguments
    );
}

void PyPlayer::onBetTurn(
    int total_stage_bet, int to_call, int min_raise, int player_stack
) {
    PYBIND11_OVERRIDE_PURE(
        void,
        IPlayer,
        onBetTurn,
        total_stage_bet,
        to_call,
        min_raise,
        player_stack
    );
}

void PyPlayer::onIllegalBetOrder(
    const std::string& expected_player
) {
    PYBIND11_OVERRIDE(
        void,
        IPlayer,
        onIllegalBetOrder,
        expected_player
    );
}

void PyPlayer::onIllegalBetValue(
    int attempted_bet,
    int total_stage_bet,
    int to_call, int min_raise, int player_stack
) {
    PYBIND11_OVERRIDE_PURE(
        void,
        IPlayer,
        onIllegalBetValue,
        attempted_bet,
        total_stage_bet,
        to_call,
        min_raise,
        player_stack
    );
}

void PyPlayer::onBetAccepted(
    const std::string& player_name,
    BetType bet_type,
    int current_bet, int total_stage_bet,
    int new_stack
) {
    PYBIND11_OVERRIDE_PURE(
        void,
        IPlayer,
        onBetAccepted,
        player_name,
        bet_type,
        current_bet,
        total_stage_bet,
        new_stack
    );
}

void PyPlayer::onShowdown(
    const std::vector<int>& community_cards,
    const std::vector<std::string>& player_names,
    const std::vector<Hand>& player_hands
) {
    PYBIND11_OVERRIDE_PURE(
        void,
        IPlayer,
        onShowdown,
        community_cards,
        player_names,
        player_hands
    );
}

void PyPlayer::makeBetAttempt(int bet_value) {
    PYBIND11_OVERRIDE(
        void,
        IPlayer,
        makeBetAttempt,
        bet_value
    );
}

void PyPlayer::onGameStart(
    const std::vector<std::string>& player_names, const std::vector<int>& player_stacks,
    int small_blind, int big_blind
) {
    PYBIND11_OVERRIDE_PURE(
        void,
        IPlayer,
        onGameStart,
        player_names,
        player_stacks,
        small_blind,
        big_blind
    );
}

void PyPlayer::onGameEnd(
    const std::vector<std::string>& player_names, const std::vector<int>& player_stacks
) {
    PYBIND11_OVERRIDE_PURE(
        void,
        IPlayer,
        onGameEnd,
        player_names,
        player_stacks
    );
}

void PyPlayer::onPreflopStart() {
    PYBIND11_OVERRIDE_PURE(
        void,
        IPlayer,
        onPreflopStart
    );
}

void PyPlayer::onPreflopEnd(const std::vector<SPot>& pots) {
    PYBIND11_OVERRIDE_PURE(
        void,
        IPlayer,
        onPreflopEnd,
        pots
    );
}

void PyPlayer::onFlopStart(int card1, int card2, int card3) {
    PYBIND11_OVERRIDE_PURE(
        void,
        IPlayer,
        onFlopStart,
        card1,
        card2,
        card3
    );
}

void PyPlayer::onFlopEnd(const std::vector<SPot>& pots) {
    PYBIND11_OVERRIDE_PURE(
        void,
        IPlayer,
        onFlopEnd,
        pots
    );
}

void PyPlayer::onTurnStart(int card) {
    PYBIND11_OVERRIDE_PURE(
        void,
        IPlayer,
        onTurnStart,
        card
    );
}

void PyPlayer::onTurnEnd(const std::vector<SPot>& pots) {
    PYBIND11_OVERRIDE_PURE(
        void,
        IPlayer,
        onTurnEnd,
        pots
    );
}

void PyPlayer::onRiverStart(int card) {
    PYBIND11_OVERRIDE_PURE(
        void,
        IPlayer,
        onRiverStart,
        card
    );
}

void PyPlayer::onRiverEnd(const std::vector<SPot>& pots) {
    PYBIND11_OVERRIDE_PURE(
        void,
        IPlayer,
        onRiverEnd,
        pots
    );
}