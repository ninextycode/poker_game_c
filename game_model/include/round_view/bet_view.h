#pragma once

#include "round_view/abstract_round_data_view.h"
#include <vector>


using namespace std;

class BetView : public AbstractRoundDataView {
public:
    explicit BetView(RoundData& round_data);

    BetType decideBetType(int player_idx, int increment) const;
    void collectBet(int player_idx, int increment, BetType bet_type);
    void advanceToNextStage();

    int getValueToCallChips() const;
    int getMinRaiseToChips() const;
    bool onlyCallOrFold() const;
    bool needSmallBlind() const;
    bool needBigBlind() const;
    bool allActivePlayersAreAllin() const;

    int getEffectiveAllInTotalBetSizeChips() const;
    int getCurrentPlayerEffectiveStackChips() const;
    int getPreviousRoundsPlayerBetChips(int player_idx) const;
    int getPlayerBetChipsCurrentStage(int player_idx) const;
    const vector<int>& getPlayerBetsChipsCurrentStage() const;
    int getTotalPlayerBetChips(int player_idx) const;
    const vector<int>& getPlayerBetsChipsTotal() const;

    int getTotalPotChips() const;
    vector<Pot<>> getPotsChips() const;
    vector<Pot<>> getPotsChipsBeforeCurrentStage() const;
    vector<Pot<>> getWinningsPotsChips(const vector<int>& hand_ranks) const;

    static vector<int> winningsPotsToWinnings(
        int n_players, const vector<Pot<>>& winnings_pots
    );

    void updateEffectiveAllInBetSize();

private:
    bool validateBetValue(int total_round_bet, bool is_allin) const;
    void updateExpectedBetValues(int new_total_round_bet);

    int getCutoffBetChips(const vector<int>& bets) const;
    vector<Pot<>> buildPotsChips(vector<int> bets) const;
};
