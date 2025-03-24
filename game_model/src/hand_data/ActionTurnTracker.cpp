#include "game_model/hand_data/ActionTurnTracker.h"
#include "game_model/hand_data/HandData.h"
#include <stdexcept>
	

ActionTurnTracker::ActionTurnTracker(
    HandData* hand_data
):
    hand_data(hand_data),
    current_player_idx(0),
    end_player_idx(1), // big blind is the default end player
    small_blind_idx(0),
    big_blind_idx(1)
{
    // Dealer is the last player 
    // It is expected to have explicit calls for small blind and big blind
    // The first player to act is the player "to the left" of the dealer
    // Which is the player at index 0

    // In case of heads-up, the player at index 1 is the dealer
    // And the dealer is the small blind
    if (hand_data->n_players == 2) {
        this->current_player_idx = 1;
        this->small_blind_idx = 1;
        this->big_blind_idx = 0;
        this->end_player_idx = 0;
    }
}


ActionTurnTracker::~ActionTurnTracker() {

}


void ActionTurnTracker::smallBlind() {
    runtimeErrorIfRoundEnded();
    advanceToNextPlayer();
}

void ActionTurnTracker::bigBlind() {
    runtimeErrorIfRoundEnded();
    advanceToNextPlayer(true);
}


void ActionTurnTracker::betOrRaise() {
    runtimeErrorIfRoundEnded();
    updateEndPlayerAfterRaise();
    advanceToNextPlayer();
}


void ActionTurnTracker::checkOrCall() {
    runtimeErrorIfRoundEnded();
    advanceToNextPlayer();
}


void ActionTurnTracker::fold() {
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


void ActionTurnTracker::advanceToNextStage() {
    current_player_idx = 0;
    // iterate through the players to find the first player who can bet
    while (current_player_idx < hand_data->n_players - 1 && !canBet(current_player_idx)) {
        current_player_idx++;
    }

    // backward-iterate through the players to find the last player who can bet
    end_player_idx = hand_data->n_players - 1;
    while (end_player_idx > current_player_idx && !canBet(end_player_idx)) {
        end_player_idx--;
    }

    if (current_player_idx == end_player_idx) {
        // only one player can act in this round
        // so the round is over
        current_player_idx = -1;
    }
}


bool ActionTurnTracker::canBet(int player_idx) {
    return (
        !hand_data->player_allin[player_idx] && 
        !hand_data->player_folded[player_idx]
    );
}


void ActionTurnTracker::advanceToNextPlayer(bool bb_ignore_end_of_round_check) {
    // if the current player is the end player, the round is over
    // however, on preflop end player is "the big blind" player
    // and the "round is over" check should be ignored when the big blind bet is made
    if (!bb_ignore_end_of_round_check && current_player_idx == end_player_idx) {
        // all players have made their bets
        current_player_idx = -1;
        return;
    }

    if (hand_data->n_players_not_folded == 1) {
        // only one player is left in the game
        current_player_idx = -1;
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
}


void ActionTurnTracker::updateEndPlayerAfterRaise() {
    // find the player who is the last to make a bet before the current player
    int prev_idx = (current_player_idx - 1 + hand_data->n_players) % hand_data->n_players;

    // backward-iterate through the players to find the player who can bet
    while (!canBet(prev_idx) && prev_idx != current_player_idx) {
        prev_idx = (prev_idx - 1 + hand_data->n_players) % hand_data->n_players;
    }

    // it is possible to backtrack back to the current_player_idx
    // this is desirable behavior, as it means that the current player's bet is the last in the round
    end_player_idx = prev_idx;
}
