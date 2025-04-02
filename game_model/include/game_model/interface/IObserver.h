#ifndef GAME_MODEL_INTERFACE_IOBSERVER_H
#define GAME_MODEL_INTERFACE_IOBSERVER_H

#include <string>
#include <vector>
#include "game_model/hand_data/BetType.h"
#include "game_model/Card.h"
#include "game_model/GameData.h"

using namespace std;

class IObserver {
public:
    IObserver() {};
    virtual ~IObserver() {};

    // Game state events
    virtual void onGameStart(
        const vector<string>& player_names, const vector<int>& player_stacks,
        int small_blind, int big_blind
    ) = 0;
    virtual void onGameEnd(const vector<string>& player_names, const vector<int>& player_stacks) = 0;
    virtual void onHandStart(const vector<string>& player_names, const vector<int>& player_stacks) = 0;
    virtual void onHandEnd(const vector<string>& names, const vector<int>& stacks, const vector<SPot>& winning_pots) = 0;
    virtual void onPreflopStart() = 0;
    virtual void onPreflopEnd(const vector<SPot>& pots) = 0;
    virtual void onFlopStart(int card1, int card2, int card3) = 0;
    virtual void onFlopEnd(const vector<SPot>& pots) = 0;
    virtual void onTurnStart(int card) = 0;
    virtual void onTurnEnd(const vector<SPot>& pots) = 0;
    virtual void onRiverStart(int card) = 0;
    virtual void onRiverEnd(const vector<SPot>& pots) = 0;
    virtual void onShowdown(
        const vector<int>& community_cards,
        const vector<string>& player_names,
        const vector<Hand>& player_hands
    ) = 0;

    // Player action events
    virtual void onPlayerHandDealt(const string& player_name, const Hand& cards) = 0;
    virtual void onPlayerBetTurn(
        const string& player_name,
        int total_stage_bet, int to_call,
        int min_raise, int player_stack
    ) = 0;
    virtual void onPlayerBetAccepted(
        const string& player_name, BetType bet_type, 
        int current_bet, int total_stage_bet,
        int new_stack
    ) = 0;
};

#endif  // INTERFACE_IOBSERVER_H    