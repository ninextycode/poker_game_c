#ifndef GAME_MODEL_PYBIND_PYOBSERVER_H
#define GAME_MODEL_PYBIND_PYOBSERVER_H

#include <pybind11/pybind11.h>
#include "game_model/interface/IObserver.h"

using namespace std;

// Trampoline class for Observer
class PyObserver : public IObserver {
public:
    using IObserver::IObserver;

    void onGameStart(
        const vector<string>& player_names,
        const vector<int>& player_stacks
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
    void onPreflopEnd() override;
    void onFlopStart(int card1, int card2, int card3) override;
    void onFlopEnd() override;
    void onTurnStart(int card) override;
    void onTurnEnd() override;
    void onRiverStart(int card) override;
    void onRiverEnd() override;

    void onShowdown() override;
    void onPlayerHandDealt(
        const string& player_name,
        const Hand& cards
    ) override;
    void onPlayerBetTurn(
        const string& player_name
    ) override;
    void onPlayerBetAccepted(
        const string& player_name,
        BetType bet_type,
        int amount,
        int new_stack
    ) override;
};



#endif  // GAME_MODEL_PYBIND_PYOBSERVER_H