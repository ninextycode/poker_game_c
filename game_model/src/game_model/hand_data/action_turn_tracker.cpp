#include "game_model/hand_data/action_turn_tracker.h"
#include "game_model/hand_data/hand_data.h"
#include <stdexcept>
	

ActionTurnTracker::ActionTurnTracker(
    HandData* hand_data
):
    hand_data_(hand_data),
    current_player_idx_(0),
    end_player_idx_(1), // big blind is the default end player
    small_blind_idx_(0),
    big_blind_idx_(1)
{
    // Dealer is the last player 
    // It is expected to have explicit calls for small blind and big blind
    // The first player to act is the player "to the left" of the dealer
    // Which is the player at index 0

    // In case of heads-up, the player at index 1 is the dealer
    // And the dealer is the small blind
    if (hand_data->n_players_ == 2) {
        this->current_player_idx_ = 1;
        this->small_blind_idx_ = 1;
        this->big_blind_idx_ = 0;
        this->end_player_idx_ = 0;
    }
}


ActionTurnTracker::~ActionTurnTracker() {

}


void ActionTurnTracker::smallBlind() {
    throwErrorIfRoundEnded();
    advanceToNextPlayer();
}

void ActionTurnTracker::bigBlind() {
    throwErrorIfRoundEnded();
    advanceToNextPlayer(true);
}


void ActionTurnTracker::betOrRaise() {
    throwErrorIfRoundEnded();
    updateEndPlayerAfterRaise();
    advanceToNextPlayer();
}


void ActionTurnTracker::checkOrCall() {
    throwErrorIfRoundEnded();
    advanceToNextPlayer();
}


void ActionTurnTracker::fold() {
    throwErrorIfRoundEnded();
    advanceToNextPlayer();
}


int ActionTurnTracker::getCurrentPlayerIdx() const {
    return current_player_idx_;
}


void ActionTurnTracker::throwErrorIfRoundEnded() {
    if (current_player_idx_ == -1) {
        throw logic_error("No player can bet in this round");
    }
}


void ActionTurnTracker::advanceToNextStage() {
    current_player_idx_ = 0;
    // iterate through the players to find the first player who can bet
    while (current_player_idx_ < hand_data_->n_players_ - 1 && !canBet(current_player_idx_)) {
        current_player_idx_++;
    }

    // backward-iterate through the players to find the last player who can bet
    end_player_idx_ = hand_data_->n_players_ - 1;
    while (end_player_idx_ > current_player_idx_ && !canBet(end_player_idx_)) {
        end_player_idx_--;
    }

    if (current_player_idx_ == end_player_idx_) {
        // only one player can act in this round
        // so the round is over
        current_player_idx_ = -1;
    }
}


bool ActionTurnTracker::canBet(int player_idx) const {
    return (
        !hand_data_->players_[player_idx].allin && 
        !hand_data_->players_[player_idx].folded
    );
}


void ActionTurnTracker::advanceToNextPlayer(bool bb_ignore_end_of_round_check) {
    // if the current player is the end player, the round is over
    // however, on preflop end player is "the big blind" player
    // and the "round is over" check should be ignored when the big blind bet is made
    if (!bb_ignore_end_of_round_check && current_player_idx_ == end_player_idx_) {
        // all players have made their bets
        current_player_idx_ = -1;
        return;
    }

    if (hand_data_->n_players_not_folded_ == 1) {
        // only one player is left in the game
        current_player_idx_ = -1;
        return;
    }

    int prev_idx = current_player_idx_;
    current_player_idx_ = (current_player_idx_ + 1) % hand_data_->n_players_;
    
    while (!canBet(current_player_idx_) && prev_idx != current_player_idx_) {
        current_player_idx_ = (current_player_idx_ + 1) % hand_data_->n_players_;
    }

    if (current_player_idx_ == prev_idx) {
        current_player_idx_ = -1;  // all players are all-in or folded
    }
}


void ActionTurnTracker::updateEndPlayerAfterRaise() {
    // find the player who is the last to make a bet before the current player
    int prev_idx = (current_player_idx_ - 1 + hand_data_->n_players_) % hand_data_->n_players_;

    // backward-iterate through the players to find the player who can bet
    while (!canBet(prev_idx) && prev_idx != current_player_idx_) {
        prev_idx = (prev_idx - 1 + hand_data_->n_players_) % hand_data_->n_players_;
    }

    // it is possible to backtrack back to the current_player_idx
    // this is desirable behavior, as it means that the current player's bet is the last in the round
    end_player_idx_ = prev_idx;
}
