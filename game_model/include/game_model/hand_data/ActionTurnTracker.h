#pragma once

#include <vector>

using namespace std;

class HandData;

/**
 * ActionTurnTracker manages the order of player actions during a betting round.
 * 
 * This class is responsible for:
 * - Tracking which player should act next
 * - Managing the end-of-round conditions (when all players have acted)
 * - Handling special cases for blinds, raises, and heads-up play
 * - Determining when a betting round is complete
 * - Advancing to the next stage when appropriate
 * 
 * The tracker maintains current_player_idx to know whose turn it is,
 * and end_player_idx to know when the betting round should end.
 */
class ActionTurnTracker {
    friend class HandData;
    
public:
    ActionTurnTracker(HandData* hand_data);
    ~ActionTurnTracker();

    void smallBlind();
    void bigBlind();
    void betOrRaise();
    void checkOrCall();
    void fold();

    int getCurrentPlayerIdx() const;
    bool canBet(int player_idx) const;
    void advanceToNextStage();
    
private:
    void advanceToNextPlayer(bool bb_ignore_end_of_round_check = false);  
    void throwErrorIfRoundEnded();
    void updateEndPlayerAfterRaise();  
    
    HandData* hand_data_;
    int current_player_idx_;
    int end_player_idx_;
    int small_blind_idx_;
    int big_blind_idx_;
};
