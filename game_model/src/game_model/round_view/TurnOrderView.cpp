#include "game_model/round_view/TurnOrderView.h"
#include <stdexcept>


TurnOrderView::TurnOrderView(RoundData& round_data)
    : round_data_(round_data) {
}

RoundData& TurnOrderView::data() {
    return round_data_;
}

const RoundData& TurnOrderView::data() const {
    return round_data_;
}

int TurnOrderView::getCurrentPlayerIdx() const {
    return round_data_.current_player_idx_;
}

bool TurnOrderView::canBet(int player_idx) const {
    return (
        !round_data_.players_[player_idx].allin &&
        !round_data_.players_[player_idx].folded
    );
}

void TurnOrderView::smallBlind() {
    throwErrorIfRoundEnded();
    advanceToNextPlayer();
}

void TurnOrderView::bigBlind() {
    throwErrorIfRoundEnded();
    advanceToNextPlayer(true);
}

void TurnOrderView::bigBlindAllIn() {
    throwErrorIfRoundEnded();
    updateEndPlayerAfterBBAllIn();
    advanceToNextPlayer();
}


void TurnOrderView::betOrRaise() {
    throwErrorIfRoundEnded();
    updateEndPlayerAfterRaise();
    advanceToNextPlayer();
}

void TurnOrderView::checkOrCall() {
    throwErrorIfRoundEnded();
    advanceToNextPlayer();
}

void TurnOrderView::fold() {
    throwErrorIfRoundEnded();
    advanceToNextPlayer();
}

void TurnOrderView::throwErrorIfRoundEnded() {
    if (round_data_.current_player_idx_ == -1) {
        throw std::logic_error("No player can bet in this round");
    }
}

void TurnOrderView::advanceToNextStage() {
    round_data_.current_player_idx_ = 0;
    if (!canBet(round_data_.current_player_idx_)) {
        round_data_.current_player_idx_ = getNextPossiblePlayerIdx(round_data_.current_player_idx_);
    }

    round_data_.end_player_idx_ = round_data_.n_players_ - 1;
    if (!canBet(round_data_.end_player_idx_)) {
        round_data_.end_player_idx_ = getPreviousPossiblePlayerIdx(round_data_.end_player_idx_);
    }

    if (round_data_.current_player_idx_ == round_data_.end_player_idx_) {
        round_data_.current_player_idx_ = -1;
    }
}

void TurnOrderView::advanceToNextPlayer(bool bb_ignore_end_of_round_check) {
    if (!bb_ignore_end_of_round_check &&
        round_data_.current_player_idx_ == round_data_.end_player_idx_) {
        round_data_.current_player_idx_ = -1;
        return;
    }

    if (round_data_.n_players_not_folded_ == 1) {
        round_data_.current_player_idx_ = -1;
        return;
    }

    int prev_idx = round_data_.current_player_idx_;
    round_data_.current_player_idx_ = \
        getNextPossiblePlayerIdx(round_data_.current_player_idx_);

    if (round_data_.current_player_idx_ == prev_idx) {
        round_data_.current_player_idx_ = -1;
    }
}

void TurnOrderView::updateEndPlayerAfterRaise() {
    int prev_idx = getPreviousPlayerIdx(round_data_.current_player_idx_);

    while (!canBet(prev_idx) && prev_idx != round_data_.current_player_idx_) {
        prev_idx = getPreviousPlayerIdx(prev_idx);
    }

    round_data_.end_player_idx_ = prev_idx;
}

void TurnOrderView::updateEndPlayerAfterBBAllIn() {
    if (round_data_.big_blind_idx_ != round_data_.end_player_idx_) {
        throw runtime_error("Big blind is not the end player");
    }
    round_data_.end_player_idx_ = getPreviousPlayerIdx(round_data_.end_player_idx_);
}

int TurnOrderView::getNextPossiblePlayerIdx(int player_idx) const {
    int next_player_idx = getNextPlayerIdx(player_idx);
    while (!canBet(next_player_idx) && next_player_idx != player_idx) {
        next_player_idx = getNextPlayerIdx(next_player_idx);
    }

    if (next_player_idx == player_idx) {
        return -1;
    }
    return next_player_idx;
}

int TurnOrderView::getPreviousPossiblePlayerIdx(int player_idx) const {
    int prev_player_idx = getPreviousPlayerIdx(player_idx);
    while (!canBet(prev_player_idx) && prev_player_idx != player_idx) {
        prev_player_idx = getPreviousPlayerIdx(prev_player_idx);
    }
    
    if (prev_player_idx == player_idx) {
        return -1;
    }
    return prev_player_idx;
}

int TurnOrderView::getNextPlayerIdx(int player_idx) const {
    return (player_idx + 1) % round_data_.n_players_;
}

int TurnOrderView::getPreviousPlayerIdx(int player_idx) const {
    return (player_idx - 1 + round_data_.n_players_) % round_data_.n_players_;
}