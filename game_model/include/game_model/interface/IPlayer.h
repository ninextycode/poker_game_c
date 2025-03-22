#ifndef INTERFACE_IPLAYER_H
#define INTERFACE_IPLAYER_H

#include <string>
#include <iostream>
#include <boost/signals2.hpp>
#include "game_model/Card.h"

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
    
    // Basic turn handling
    virtual void onHandDealt(const Hand& cards) = 0;
    virtual void onBetTurn() = 0;
    
    // Error handling
    virtual void onIllegalBetOrder(const string& expected_player) = 0;
    virtual void onIllegalBetValue(int to_call, int min_raise, int player_stack) = 0;
    
    // Bet confirmation
    virtual void onBetAccepted(
        const string& player_name,
        BetType bet_type, int amount, int new_stack
    ) = 0;
    
    virtual void makeBetAttempt(int bet_value) {
        player_bet_attempt(bet_value);
    }

    PlayerBetAttempt player_bet_attempt;
};

#endif  // INTERFACE_IPLAYER_H