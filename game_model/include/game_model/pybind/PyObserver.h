#ifndef GAME_MODEL_PYBIND_PYOBSERVER_H
#define GAME_MODEL_PYBIND_PYOBSERVER_H

#include "game_model/interface/IObserver.h"

using namespace std;

// Trampoline class for Observer
class PyObserver : public IObserver {
public:
    using IObserver::IObserver;

    void onGameStart(
        const vector<string>& player_names,
        const vector<int>& player_stacks,
        int small_blind, int big_blind
    ) override;
    void onGameEnd(
        const vector<string>& player_names,
        const vector<int>& player_stacks
    ) override;
    void onHandStart(
        const vector<string>& player_names,
        const vector<int>& player_stacks
    ) override;
    void onHandEnd(
        const vector<string>& names,
        const vector<int>& stacks, 
        const vector<SPot>& winning_pots
    ) override;
    void onPreflopStart() override;
    void onPreflopEnd(const vector<SPot>& pots) override;
    void onFlopStart(int card1, int card2, int card3) override;
    void onFlopEnd(const vector<SPot>& pots) override;
    void onTurnStart(int card) override;
    void onTurnEnd(const vector<SPot>& pots) override;
    void onRiverStart(int card) override;
    void onRiverEnd(const vector<SPot>& pots) override;

    void onShowdown(
        const vector<int>& community_cards,
        const vector<string>& player_names,
        const vector<Hand>& player_hands
    ) override;
    
    void onPlayerHandDealt(
        const string& player_name,
        const Hand& cards
    ) override;
    
    void onPlayerBetTurn(
        const string& player_name,
        int total_stage_bet, int to_call,
        int min_raise, int player_stack
    ) override;
    
    void onPlayerBetAccepted(
        const string& player_name,
        BetType bet_type,
        int current_bet, int total_stage_bet,
        int new_stack
    ) override;
};

#endif  // GAME_MODEL_PYBIND_PYOBSERVER_H