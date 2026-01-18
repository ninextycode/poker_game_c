#include "round_view/turn_order_view.h"
#include <stdexcept>


TurnOrderView::TurnOrderView(RoundData& round_data)
    : AbstractRoundDataView(round_data) {
}

int TurnOrderView::getCurrentPlayerIdx() const {
    return data_ref().current_player_idx_;
}

bool TurnOrderView::canBet(int player_idx) const {
    return (
        !data_ref().players_data_.allin[player_idx] &&
        !data_ref().players_data_.folded[player_idx]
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
    if (data_ref().current_player_idx_ == -1) {
        throw std::logic_error("No player can bet in this round");
    }
}

void TurnOrderView::advanceToNextStage() {
    data_ref().current_player_idx_ = 0;
    if (!canBet(data_ref().current_player_idx_)) {
        data_ref().current_player_idx_ = getNextPossiblePlayerIdx(data_ref().current_player_idx_);
    }

    data_ref().end_player_idx_ = data_ref().n_players_ - 1;
    if (!canBet(data_ref().end_player_idx_)) {
        data_ref().end_player_idx_ = getPreviousPossiblePlayerIdx(data_ref().end_player_idx_);
    }

    if (data_ref().current_player_idx_ == data_ref().end_player_idx_) {
        data_ref().current_player_idx_ = -1;
    }
}

void TurnOrderView::advanceToNextPlayer(bool bb_ignore_end_of_round_check) {
    if (!bb_ignore_end_of_round_check &&
        data_ref().current_player_idx_ == data_ref().end_player_idx_) {
        data_ref().current_player_idx_ = -1;
        return;
    }

    if (data_ref().n_players_not_folded_ == 1) {
        data_ref().current_player_idx_ = -1;
        return;
    }

    int prev_idx = data_ref().current_player_idx_;
    data_ref().current_player_idx_ = \
        getNextPossiblePlayerIdx(data_ref().current_player_idx_);

    if (data_ref().current_player_idx_ == prev_idx) {
        data_ref().current_player_idx_ = -1;
    }
}

void TurnOrderView::updateEndPlayerAfterRaise() {
    int prev_idx = getPreviousPlayerIdx(data_ref().current_player_idx_);

    while (!canBet(prev_idx) && prev_idx != data_ref().current_player_idx_) {
        prev_idx = getPreviousPlayerIdx(prev_idx);
    }

    data_ref().end_player_idx_ = prev_idx;
}

void TurnOrderView::updateEndPlayerAfterBBAllIn() {
    if (data_ref().big_blind_idx_ != data_ref().end_player_idx_) {
        throw runtime_error("Big blind is not the end player");
    }
    data_ref().end_player_idx_ = getPreviousPlayerIdx(data_ref().end_player_idx_);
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
    return (player_idx + 1) % data_ref().n_players_;
}

int TurnOrderView::getPreviousPlayerIdx(int player_idx) const {
    return (player_idx - 1 + data_ref().n_players_) % data_ref().n_players_;
}
