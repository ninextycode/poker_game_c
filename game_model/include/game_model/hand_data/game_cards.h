#pragma once

#include "game_model/hand_data/hand.h"
#include <vector>


using namespace std;


class HandData;

/**
 * GameCards manages community cards and hand evaluation during a poker hand.
 * 
 * This class is responsible for:
 * - Managing the community cards (flop, turn, river)
 * - Providing access to community cards in different formats
 * - Evaluating hand strengths using the ompeval library
 * - Generating hand rankings for showdown scenarios
 * - Maintaining the progression of community cards through betting rounds
 * 
 * Note: With the PlayerState consolidation, player hands are now stored
 * in HandData's players vector rather than in this class. This class
 * focuses purely on community cards and hand evaluation logic.
 */
class GameCards {
    friend class HandData;
    
public:
    GameCards(HandData* hand_data);

    void setFlop(int card1, int card2, int card3);
    void setTurn(int card);
    void setRiver(int card);

    void dealPlayerHands(const vector<Hand>& hands);
    void dealPlayerHand(int player_idx, const Hand& hand);
    
    array<int, 3> getFlop() const;
    int getTurn() const;
    int getRiver() const;

    bool allHandsDealt() const;

    const vector<int>& getCommunityCards() const;
    const vector<Hand>& getHands() const;
    vector<int> getHandRanks();

    // Get equity (0-1 probability of winning) for each player in the pot
    vector<double> getEquity(const vector<int>& pot_players) const;
private:
    HandData* hand_data_;
    vector<int> community_cards_;
    int n_hands_dealt_;
};
