#include "game_model/hand_data/BetCollector.h"
#include "game_model/hand_data/HandData.h"
#include <algorithm>
#include <limits>


BetCollector::BetCollector(HandData* hand_data):
    hand_data(hand_data),
    current_round_player_bets(hand_data->n_players, 0),
    prev_rounds_player_bets(hand_data->n_players, 0) {
}


BetCollector::~BetCollector() {}


int BetCollector::getPreviousRoundsPlayerBet(int player_idx) {
    return prev_rounds_player_bets[player_idx];
}


int BetCollector::getCurrentStageBet(int player_idx) {
    return current_round_player_bets[player_idx];
}


int BetCollector::getTotalPlayerBet(int player_idx) {
    return current_round_player_bets[player_idx] + prev_rounds_player_bets[player_idx];
}


void BetCollector::collectBet(int player_id, int amount) {
    current_round_player_bets[player_id] += amount;
}

void BetCollector::advanceToNextStage() {
    for (int i = 0; i < hand_data->n_players; i++) {
        prev_rounds_player_bets[i] += current_round_player_bets[i];
        current_round_player_bets[i] = 0;
    }
}


vector<Pot> BetCollector::getTotalPots() {
    vector<Pot> pots;
    vector<int> bets(hand_data->n_players, 0);
    for (int i = 0; i < hand_data->n_players; i++) {
        bets[i] = current_round_player_bets[i] + prev_rounds_player_bets[i];
    }
    return buildPots(bets);
}


vector<Pot> BetCollector::getPotsBeforeCurrentStage() {
    vector<Pot> pots;
    vector<int> bets(hand_data->n_players, 0);
    for (int i = 0; i < hand_data->n_players; i++) {
        bets[i] = prev_rounds_player_bets[i];
    }
    return buildPots(bets);
}


// get the cutoff for the pot with the most participants, pot with widest participation
// this is the minimum bet that players have to match to participate in the pot
int BetCollector::getCutoffBet(const vector<int>& bets) {
    int cutoff_bet = -1;
    for (size_t i = 0; i < bets.size(); i++) {
        if (hand_data->player_folded[i] || bets[i] == 0) {
            continue;
        } else {
            cutoff_bet = cutoff_bet < 0 ? bets[i] : min(cutoff_bet, bets[i]);
        }
    }
    return cutoff_bet;
}


vector<Pot> BetCollector::buildPots(vector<int> bets) {
    vector<Pot> pots;

    int cutoff_bet = getCutoffBet(bets);

    while (cutoff_bet > 0) {
        Pot pot;
        for (size_t i = 0; i < bets.size(); i++) {
            if (bets[i] > 0) {
                int value = min(bets[i], cutoff_bet);
                pot.amount += value;
                bets[i] -= value;
                if (!hand_data->player_folded[i]) {
                    pot.players.push_back(i);
                }
            }
        }
        pots.push_back(pot);
        cutoff_bet = getCutoffBet(bets);
    }

    return pots;
}


vector<Pot> BetCollector::getWinningsPots(vector<int> hand_ranks) {
    vector<Pot> pots = getTotalPots();
    vector<Pot> winnings_pots;

    for (size_t i = 0; i < pots.size(); i++) {
        // Find best hand rank among players in this pot
        Pot winnings_pot;
        winnings_pot.amount = pots[i].amount;
        int best_rank = numeric_limits<int>::min();
        for (int player_idx : pots[i].players) {
            if (hand_data->player_folded[player_idx]) {
                continue;
            }
            if (hand_ranks[player_idx] > best_rank) {
                best_rank = hand_ranks[player_idx];
                winnings_pot.players = {player_idx};
            } else if (hand_ranks[player_idx] == best_rank) {
                winnings_pot.players.clear();
                winnings_pot.players.push_back(player_idx);
            }
        }

        winnings_pots.push_back(winnings_pot);        
    }

    return winnings_pots;
}


vector<int> BetCollector::winningsPotsToWinnings(int n_players, vector<Pot> winnings_pots) {
    vector<int> wins(n_players, 0);

    for (size_t i = 0; i < winnings_pots.size(); i++) {
        const Pot& pot = winnings_pots[i];
        int winner_count = pot.players.size();
        int share = pot.amount / winner_count;
        int share_remainder = pot.amount % winner_count;
        for (int player_idx : pot.players) {
            wins[player_idx] += share;
            if (share_remainder > 0) {
                wins[player_idx] += 1;
                share_remainder -= 1;
            }
        }
    }

    return wins;
}