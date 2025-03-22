#ifndef GAME_MODEL_HAND_DATA_ACTION_TURN_TRACKER_H
#define GAME_MODEL_HAND_DATA_ACTION_TURN_TRACKER_H

#include <vector>

using namespace std;

class HandData;


class ActionTurnTracker {
public:
    ActionTurnTracker(HandData* hand_data);
    ~ActionTurnTracker();

    void betOrRaise();
    void checkOrCall();
    void fold();
    
    void allinRaise();
    void allinCall();

    int getCurrentPlayerIdx();
    void advanceToNextStage();
    void advanceToNextPlayer();  
    bool canBet(int player_idx);
    
private:
    void runtimeErrorIfRoundEnded();
    void updateEndPlayerAfterRaise();  
    
    HandData* hand_data;
    int current_player_idx;
    int end_player_idx;
};

#endif  // GAME_MODEL_HAND_DATA_ACTION_TURN_TRACKER_H