#pragma once

#include "game_model/round_view/RoundData.h"


class TurnOrderView {
public:
    explicit TurnOrderView(RoundData& round_data);

    RoundData& data();
    const RoundData& data() const;

    int getCurrentPlayerIdx() const;
    bool canBet(int player_idx) const;

    void smallBlind();
    void bigBlind();
    void bigBlindAllIn();
    void betOrRaise();
    void checkOrCall();
    void fold();

    void advanceToNextStage();

private:
    void throwErrorIfRoundEnded();
    void advanceToNextPlayer(bool bb_ignore_end_of_round_check = false);
    void updateEndPlayerAfterRaise();
    void updateEndPlayerAfterBBAllIn();

    int getNextPossiblePlayerIdx(int player_idx) const;
    int getPreviousPossiblePlayerIdx(int player_idx) const;

    int getNextPlayerIdx(int player_idx) const;
    int getPreviousPlayerIdx(int player_idx) const;

    RoundData& round_data_;
};
