#ifndef GAME_MODEL_HAND_DATA_ACTION_TURN_TRACKER_H
#define GAME_MODEL_HAND_DATA_ACTION_TURN_TRACKER_H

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
    void runtimeErrorIfRoundEnded();
    void updateEndPlayerAfterRaise();  
    
    HandData* hand_data;
    int current_player_idx;
    int end_player_idx;
    int small_blind_idx;
    int big_blind_idx;
};

#endif  // GAME_MODEL_HAND_DATA_ACTION_TURN_TRACKER_H