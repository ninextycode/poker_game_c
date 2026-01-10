#pragma once

#include "game_model/round_view/round_data.h"
#include <vector>


using namespace std;

class BetView {
public:
    explicit BetView(RoundData& round_data);
    void bind(RoundData& round_data);

    BetType decideBetType(int player_idx, int amount);
    void collectBet(int player_idx, int amount, BetType bet_type);
    void advanceToNextStage();

    int getValueToCall() const;
    int getMinRaiseTo() const;
    bool onlyCallOrFold() const;
    bool needSmallBlind() const;
    bool needBigBlind() const;
    bool allActivePlayersAreAllin() const;

    int getEffectiveAllInTotalBetSize() const;
    int getCurrentPlayerEffectiveStack() const;
    int getPreviousRoundsPlayerBet(int player_idx) const;
    int getCurrentStageBet(int player_idx) const;
    int getTotalPlayerBet(int player_idx) const;
    const vector<int>& getPlayerBetsTotal() const;

    int getTotalPot() const;
    vector<Pot> getTotalPots() const;
    vector<Pot> getPotsBeforeCurrentStage() const;
    vector<Pot> getWinningsPots(const vector<int>& hand_ranks) const;

    static vector<int> winningsPotsToWinnings(
        int n_players, const vector<Pot>& winnings_pots
    );

    void updateEffectiveAllInBetSize();
private:
    bool validateBetValue(int total_round_bet, bool is_allin) const;
    void updateExpectedBetValues(int new_total_round_bet);


    int getCutoffBet(const vector<int>& bets) const;
    vector<Pot> buildPots(vector<int> bets) const;

    RoundData* round_data_;
};
