#include "game_model/pybind/PyPlayer.h"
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

void PyPlayer::onHandDealt(const Hand& cards) {
    PYBIND11_OVERRIDE_PURE(
        void,               // Return type
        IPlayer,             // Parent class
        onHandDealt,        // Function name
        cards               // Arguments
    );
}

void PyPlayer::onBetTurn(
    int total_bet, int to_call, int min_raise, int player_stack
) {
    PYBIND11_OVERRIDE_PURE(
        void,
        IPlayer,
        onBetTurn,
        total_bet,
        to_call,
        min_raise,
        player_stack
    );
}

void PyPlayer::onIllegalBetOrder(
    const std::string& expected_player
) {
    PYBIND11_OVERRIDE_PURE(
        void,
        IPlayer,
        onIllegalBetOrder,
        expected_player
    );
}

void PyPlayer::onIllegalBetValue(
    int total_stage_bet, int to_call, int min_raise, int player_stack
) {
    PYBIND11_OVERRIDE_PURE(
        void,
        IPlayer,
        onIllegalBetValue,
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