#ifndef GAME_MODEL_PYBIND_PYPLAYER_H
#define GAME_MODEL_PYBIND_PYPLAYER_H

#include "game_model/interface/IPlayer.h"
#include "game_model/Card.h"
#include "game_model/BetType.h"
#include <vector>
#include <string>

using namespace std;

// Trampoline class for Player
class PyPlayer : public IPlayer {
public:
    using IPlayer::IPlayer;
    const string& getName() override;
    void onHandDealt(const Hand& cards) override;
    void onBetTurn(
        int total_bet, int to_call, int min_raise, int player_stack
    ) override;
    void onIllegalBetOrder(
        const string& expected_player
    ) override;
    void onIllegalBetValue(
        int total_stage_bet, int to_call, int min_raise, int player_stack
    ) override;
    void onBetAccepted(
        const string& player_name,
        BetType bet_type,
        int current_bet, int total_stage_bet,
        int new_stack
    ) override;
    void onShowdown(
        const vector<int>& community_cards,
        const vector<string>& player_names,
        const vector<Hand>& player_hands
    ) override;
    void makeBetAttempt(int bet_value) override;
};

#endif // GAME_MODEL_PYBIND_PYPLAYER_H