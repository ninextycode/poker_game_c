#pragma once

#include <vector>
#include "game_model/hand_data/pot.h"


using namespace std;


class HandData;

/**
 * BetCollector manages all betting amounts and pot calculations during a hand.
 * 
 * This class is responsible for:
 * - Collecting and tracking all player bets across different betting rounds
 * - Maintaining separate tracking for current round bets vs. previous rounds
 * - Building side pots when players have different bet amounts (all-ins)
 * - Calculating pot equity and determining winners for each pot
 * - Converting total player bets into structured pot objects
 * - Handling complex pot splitting scenarios with multiple all-ins
 * 
 * The collector maintains three bet vectors:
 * - current_round_player_bets: bets in the current betting round
 * - prev_rounds_player_bets: accumulated bets from previous rounds
 * - total_player_bets: total bets across all rounds for pot calculations
 */
class BetCollector {
    friend class HandData;
    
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

    int getPreviousRoundsPlayerBet(int player_idx) const;
    int getCurrentStageBet(int player_idx) const;
    int getTotalPlayerBet(int player_idx) const;
    const vector<int>& getPlayerBetsTotal() const;

private:
    int getCutoffBet(const vector<int>& bets) const;
    vector<Pot> buildPots(vector<int> bets) const;

    HandData* hand_data_;
    vector<int> current_round_player_bets_;
    vector<int> prev_rounds_player_bets_;
    vector<int> total_player_bets_;
};
