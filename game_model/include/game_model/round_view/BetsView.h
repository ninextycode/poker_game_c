#pragma once

#include "game_model/round_view/RoundData.h"
#include <vector>


using namespace std;

class BetsView {
public:
    explicit BetsView(RoundData& round_data);

    RoundData& data();
    const RoundData& data() const;

    BetType decideBetType(int player_idx, int amount);
    void collectBet(int player_idx, int amount, BetType bet_type);
    void advanceToNextStage();

    int getValueToCall() const;
    int getMinRaiseTo() const;
    bool onlyCallOrFold() const;
    bool needSmallBlind() const;
    bool needBigBlind() const;

    int getPreviousRoundsPlayerBet(int player_idx) const;
    int getCurrentStageBet(int player_idx) const;
    int getTotalPlayerBet(int player_idx) const;
    const vector<int>& getPlayerBetsTotal() const;

    vector<Pot> getTotalPots() const;
    vector<Pot> getPotsBeforeCurrentStage() const;
    vector<Pot> getWinningsPots(const vector<int>& hand_ranks) const;

    static vector<int> winningsPotsToWinnings(
        int n_players, const vector<Pot>& winnings_pots
    );

private:
    bool validateBetValue(int total_round_bet, bool is_allin) const;
    void updateExpectedBetValues(int new_total_round_bet);

    int getCutoffBet(const vector<int>& bets) const;
    vector<Pot> buildPots(vector<int> bets) const;

    RoundData& round_data_;
};
