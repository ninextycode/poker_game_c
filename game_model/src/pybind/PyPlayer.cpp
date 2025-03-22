#include "game_model/pybind/PyPlayer.h"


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

void PyPlayer::onBetTurn() {
    PYBIND11_OVERRIDE_PURE(
        void,
        IPlayer,
        onBetTurn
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
    int to_call, int min_raise,
    int player_stack
) {
    PYBIND11_OVERRIDE_PURE(
        void,
        IPlayer,
        onIllegalBetValue,
        to_call,
        min_raise,
        player_stack
    );
}

void PyPlayer::onBetAccepted(
    const std::string& player_name,
    BetType bet_type,
    int amount,
    int new_stack
) {
    PYBIND11_OVERRIDE_PURE(
        void,
        IPlayer,
        onBetAccepted,
        player_name,
        bet_type,
        amount,
        new_stack
    );
}