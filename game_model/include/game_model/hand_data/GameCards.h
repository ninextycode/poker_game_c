#ifndef GAME_MODEL_HAND_DATA_GAMECARDS_H
#define GAME_MODEL_HAND_DATA_GAMECARDS_H

#include "game_model/Card.h"
#include "game_model/Combination.h"
#include <vector>


using namespace std;


class HandData;


class GameCards {
public:
    GameCards(HandData* hand_data);

    void setPlayerHand(int player_idx, Hand hand);
    void foldPlayerHand(int player_idx);
    Hand getPlayerHand(int player_idx) const;

    void setFlop(int card1, int card2, int card3);
    void setTurn(int card);
    void setRiver(int card);
    
    array<int, 3> getFlop();
    int getTurn();
    int getRiver();

    const vector<int>& getCommunityCards() const;
    const vector<Hand>& getHands() const;
    vector<int> getHandRanks();

private:
    HandData* hand_data;
    vector<Hand> player_hands;
    vector<int> community_cards;
};

#endif  // GAME_MODEL_HAND_DATA_GAMECARDS_H
