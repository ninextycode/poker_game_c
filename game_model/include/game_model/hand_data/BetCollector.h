#ifndef GAME_MODEL_HAND_DATA_BET_COLLECTOR_H
#define GAME_MODEL_HAND_DATA_BET_COLLECTOR_H

#include <vector>
#include "game_model/hand_data/Pot.h"


using namespace std;


class HandData;


class BetCollector {
public:
    static vector<int> winningsPotsToWinnings(
        int n_players, const vector<Pot>& winnings_pots
    );

    BetCollector(HandData* hand_data);
    virtual ~BetCollector();

    void collectBet(int player_idx, int amount);

    void advanceToNextStage();

    vector<Pot> getTotalPots() const;
    vector<Pot> getPotsBeforeCurrentStage() const;

    vector<Pot> getWinningsPots(vector<int> hand_ranks) const;

    int getPreviousRoundsPlayerBet(int player_idx);
    int getCurrentStageBet(int player_idx);
    int getTotalPlayerBet(int player_idx);

private:
    int getCutoffBet(const vector<int>& bets) const;
    vector<Pot> buildPots(vector<int> bets) const;

    HandData* hand_data;
    vector<int> current_round_player_bets;
    vector<int> prev_rounds_player_bets;
    vector<int> total_player_bets;
};



#endif  // GAME_MODEL_HAND_DATA_BET_COLLECTOR_H