#ifndef GAME_MODEL_INTERFACE_IPLAYER_H
#define GAME_MODEL_INTERFACE_IPLAYER_H

#include <string>
#include <iostream>
#include <boost/signals2.hpp>
#include "game_model/hand_data/Hand.h"
#include "game_model/hand_data/BetType.h"
#include "game_model/SPot.h"

using namespace std;
using namespace boost::signals2;


// decision is encoded as an integer
// -1: fold, 0: check, >0: call/bet/raise
using PlayerBetAttempt = signal<void (int)>;


class IPlayer {
// TODO should be private
public:
    IPlayer() {};
    virtual const string& getName() = 0;
    virtual ~IPlayer() {
        cout << "Player at " << static_cast<const void*>(this) << " destroyed" << endl;
    };
    
    // Game state events
    virtual void onGameStart(
        const vector<string>& player_names, const vector<int>& player_stacks,
        int small_blind, int big_blind
    ) = 0;
    virtual void onGameEnd(const vector<string>& player_names, const vector<int>& player_stacks) = 0;
    virtual void onPreflopStart() = 0;
    virtual void onPreflopEnd(const vector<SPot>& pots) = 0;
    virtual void onFlopStart(int card1, int card2, int card3) = 0;
    virtual void onFlopEnd(const vector<SPot>& pots) = 0;
    virtual void onTurnStart(int card) = 0;
    virtual void onTurnEnd(const vector<SPot>& pots) = 0;
    virtual void onRiverStart(int card) = 0;
    virtual void onRiverEnd(const vector<SPot>& pots) = 0;
    
    // Basic turn handling
    virtual void onHandDealt(const Hand& cards) = 0;
    virtual void onBetTurn(
        int total_stage_bet, int to_call, int min_raise, int player_stack
    ) = 0;
    
    // Error handling
    virtual void onIllegalBetOrder(const string& expected_player) {
        throw logic_error(
            "Illegal bet order. Expected: " + expected_player + 
            ", got: " + getName()
        );
    }

    virtual void onIllegalBetValue(
        int attempted_bet,
        int total_stage_bet,
        int to_call, int min_raise, int player_stack
    ) = 0;
    
    // Bet confirmation
    virtual void onBetAccepted(
        const string& player_name,
        BetType bet_type, 
        int current_bet, int total_stage_bet,
        int new_stack
    ) = 0;
    
    virtual void makeBetAttempt(int bet_value) {
        player_bet_attempt(bet_value);
    }

    virtual void onShowdown(
        const vector<int>& community_cards,
        const vector<string>& player_names,
        const vector<Hand>& player_hands
    ) = 0;

    virtual void onHandStart(
        const vector<string>& player_names, const vector<int>& player_stacks
    ) = 0;
    virtual void onHandEnd(
        const vector<string>& names, const vector<int>& stacks, const vector<SPot>& winning_pots
    ) = 0;

    PlayerBetAttempt player_bet_attempt;
};

#endif  // INTERFACE_IPLAYER_H