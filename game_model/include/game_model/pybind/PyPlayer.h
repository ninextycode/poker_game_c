#ifndef GAME_MODEL_PYBIND_PYPLAYER_H
#define GAME_MODEL_PYBIND_PYPLAYER_H

#include <pybind11/pybind11.h>
#include "game_model/BetType.h"
#include "game_model/Card.h"
#include "game_model/interface/IPlayer.h"

using namespace std;

// Trampoline class for Player
class PyPlayer : public IPlayer {
public:
    using IPlayer::IPlayer;
    const string& getName() override;
    void onHandDealt(const Hand& cards) override;
    void onBetTurn() override;
    void onIllegalBetOrder(
        const string& expected_player
    ) override;
    void onIllegalBetValue(
        int to_call, int min_raise, int player_stack
    ) override;
    void onBetAccepted(
        const string& player_name,
        BetType bet_type, int amount, int new_stack
    ) override;
};

#endif // GAME_MODEL_PYBIND_PYPLAYER_H