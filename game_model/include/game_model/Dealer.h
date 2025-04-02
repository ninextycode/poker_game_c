#ifndef GAME_MODEL_DEALER_H
#define GAME_MODEL_DEALER_H

/**
 * Dealer class is responsible for dealing cards to players.
 * It should be possible to extend this class to support pre-defined situations.
 */

#include "game_model/Deck.h"
#include "game_model/hand_data/Hand.h"
#include <array>
#include <string>
#include <map>
#include <iostream>


using namespace std;

class IDealer {
public:
    IDealer() {};
    virtual ~IDealer(){
        cout << "Dealer at " << static_cast<const void*>(this) << " destroyed" << endl;
    };
    
    virtual Hand dealHand(const string& player_name) = 0;
    virtual array<int, 3> dealFlop() = 0;
    virtual int dealTurn() = 0;
    virtual int dealRiver() = 0;
    virtual void reset() = 0;
};

class SimpleDealer : public IDealer {
public:
    SimpleDealer(unsigned seed = 0);
    ~SimpleDealer() override;
    Hand dealHand(const string& player_name) override;
    array<int, 3> dealFlop() override;
    int dealTurn() override;
    int dealRiver() override;
    void reset() override;
private:
    Deck deck;
};

#endif  // GAME_MODEL_DEALER_H