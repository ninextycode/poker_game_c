#pragma once

#include <vector>

using namespace std;

class HandData;


class ActionTurnTracker {
public:
    ActionTurnTracker(HandData* hand_data);
    ~ActionTurnTracker();

    void smallBlind();
    void bigBlind();
    void betOrRaise();
    void checkOrCall();
    void fold();

    int getCurrentPlayerIdx();
    void advanceToNextStage();
    bool canBet(int player_idx);
    
private:
    void advanceToNextPlayer(bool bb_ignore_end_of_round_check = false);  
    void throwErrorIfRoundEnded();
    void updateEndPlayerAfterRaise();  
    
    HandData* hand_data;
    int current_player_idx;
    int end_player_idx;
    int small_blind_idx;
    int big_blind_idx;
};
