#ifndef GAME_MODEL_SIMPLEOBSERVER_H
#define GAME_MODEL_SIMPLEOBSERVER_H 

#include "game_model/interface/IObserver.h"
#include "game_model/Card.h"
#include "game_model/Combination.h"
#include <iostream>
#include <string>
#include <vector>

class SimpleObserver : public IObserver {
public:
    SimpleObserver(const string& prefix = "[SimpleObserver]: ");
    SimpleObserver(ostream* os, const string& prefix);

    void onGameStart(
        const vector<string>& player_names, const vector<int>& player_stacks,
        int small_blind, int big_blind
    ) override;
    void onGameEnd(const vector<string>& player_names, const vector<int>& player_stacks) override;
    void onHandStart(const vector<string>& player_names, const vector<int>& player_stacks) override;
    void onHandEnd(const vector<string>& names, const vector<int>& stacks, const vector<SPot>& winning_pots) override;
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
    void onPlayerHandDealt(const string& player_name, const Hand& cards) override;
    void onPlayerBetTurn(const string& player_name, int total_stage_bet, int to_call, int min_raise, int player_stack) override;
    void onPlayerBetAccepted(const string& player_name, BetType bet_type, int current_bet, int total_stage_bet, int new_stack) override;

    void switchStream(ostream* os); 

private:
    void logCommunityCards();

    ostream& get_os();
    ostream* os;
    string prefix;

    int hand_count;

    vector<int> community_cards;

    void printHandPots(const vector<SPot>& pots);
};

#endif  // GAME_MODEL_SIMPLEOBSERVER_H
