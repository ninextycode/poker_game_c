#ifndef GAME_MODEL_PYBIND_PYPLAYER_H
#define GAME_MODEL_PYBIND_PYPLAYER_H

#include "game_model/interface/IPlayer.h"
#include "game_model/hand_data/Hand.h"
#include "game_model/hand_data/BetType.h"
#include "game_model/SPot.h"
#include <vector>
#include <string>

using namespace std;

// Trampoline class for Player
class PyPlayer : public IPlayer {
public:
    using IPlayer::IPlayer;
    const string& getName() override;

    void onGameStart(
        const vector<string>& player_names, const vector<int>& player_stacks,
        int small_blind, int big_blind
    ) override;
    void onGameEnd(const vector<string>& player_names, const vector<int>& player_stacks) override;
    
    void onPreflopStart() override;
    void onHandDealt(const Hand& cards) override;
    void onPreflopEnd(const vector<SPot>& pots) override;

    void onFlopStart(int card1, int card2, int card3) override;
    void onFlopEnd(const vector<SPot>& pots) override;

    void onTurnStart(int card) override;
    void onTurnEnd(const vector<SPot>& pots) override;

    void onRiverStart(int card) override;
    void onRiverEnd(const vector<SPot>& pots) override;

    void onBetTurn(
        int total_stage_bet, int to_call, int min_raise, int player_stack
    ) override;
    void onIllegalBetOrder(
        const string& expected_player
    ) override;
    void onIllegalBetValue(
        int attempted_bet,
        int total_stage_bet,
        int to_call, int min_raise, int player_stack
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
    
    void onHandStart(
        const vector<string>& player_names, const vector<int>& player_stacks
    ) override;

    void onHandEnd(
        const vector<string>& names, const vector<int>& stacks, const vector<SPot>& winning_pots
    ) override;

    void makeBetAttempt(int bet_value) override;
};

#endif // GAME_MODEL_PYBIND_PYPLAYER_H