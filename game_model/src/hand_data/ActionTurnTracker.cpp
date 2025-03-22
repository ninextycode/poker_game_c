#include "game_model/hand_data/ActionTurnTracker.h"
#include "game_model/hand_data/HandData.h"
#include <stdexcept>
	

ActionTurnTracker::ActionTurnTracker(
    HandData* hand_data
):
    hand_data(hand_data),
    current_player_idx(0),
    end_player_idx(hand_data->n_players - 1)
{
    // Dealer is the last player 
    // It is expected to have explicit calls for small blind and big blind
    // The first player to act is the player "to the left" of the dealer
    // Which is the player at index 0

    // In case of heads-up, the player at index 1 is the dealer
    // And the dealer is the small blind
    if (hand_data->n_players == 2) {
        this->current_player_idx = 1;
        this->end_player_idx = 0;
    }
}


ActionTurnTracker::~ActionTurnTracker() {

}


void ActionTurnTracker::betOrRaise() {
    runtimeErrorIfRoundEnded();
    advanceToNextPlayer();
    updateEndPlayerAfterRaise();
}


void ActionTurnTracker::checkOrCall() {
    runtimeErrorIfRoundEnded();
    advanceToNextPlayer();
}


void ActionTurnTracker::fold() {
    runtimeErrorIfRoundEnded();
    advanceToNextPlayer();
}


void ActionTurnTracker::allinRaise() {
    runtimeErrorIfRoundEnded();
    advanceToNextPlayer();
    updateEndPlayerAfterRaise();
}


void ActionTurnTracker::allinCall() {
    runtimeErrorIfRoundEnded();
    advanceToNextPlayer();
}


int ActionTurnTracker::getCurrentPlayerIdx() {
    return current_player_idx;
}


void ActionTurnTracker::runtimeErrorIfRoundEnded() {
    if (current_player_idx == -1) {
        throw runtime_error("No player can bet in this round");
    }
}


#include <iostream>
void ActionTurnTracker::advanceToNextStage() {
    current_player_idx = 0;
    while (current_player_idx < hand_data->n_players - 1 && !canBet(current_player_idx)) {
        current_player_idx++;
    }

    end_player_idx = hand_data->n_players - 1;
    while (end_player_idx >= current_player_idx && !canBet(end_player_idx)) {
        end_player_idx--;
    }

    if (current_player_idx == end_player_idx) {
        // only one player can act in this round
        // so the round is over
        current_player_idx = -1;
    }
    cout << "Current player: " << current_player_idx << endl;
    cout << "End player: " << end_player_idx << endl;
}


bool ActionTurnTracker::canBet(int player_idx) {
    return (
        !hand_data->player_allin[player_idx] && 
        !hand_data->player_folded[player_idx]
    );
}


void ActionTurnTracker::advanceToNextPlayer() {
    if (current_player_idx == end_player_idx) {
        // all players have made their bets
        current_player_idx = -1;
        cout << "All players have made their bets" << endl;
        return;
    }

    int n_checked = 0;
    current_player_idx = (current_player_idx + 1) % hand_data->n_players;
    
    while (!canBet(current_player_idx) && n_checked < hand_data->n_players) {
        current_player_idx = (current_player_idx + 1) % hand_data->n_players;
        n_checked++;
    }

    if (n_checked >= hand_data->n_players) {
        current_player_idx = -1;  // all players are all-in or folded
    }
    cout << "Current player: " << current_player_idx << endl;
    cout << "End player: " << end_player_idx << endl;
}


void ActionTurnTracker::updateEndPlayerAfterRaise() {
    // find the player who is the last to make a bet before the current player
    int prev_idx = (current_player_idx - 1 + hand_data->n_players) % hand_data->n_players;

    while (canBet(prev_idx) && prev_idx != current_player_idx) {
        prev_idx = (prev_idx - 1 + hand_data->n_players) % hand_data->n_players;
    }

    // it is possible to backtrack back to the current_player_idx
    // this is desirable behavior, as it means that the current player's bet is the last in the round
    end_player_idx = prev_idx;

    cout << "updateEndPlayerAfterRaise" << endl;
    cout << "Current player: " << current_player_idx << endl;
    cout << "End player: " << end_player_idx << endl;
}
