#pragma once

#include "hand_data/bet_type.h"
#include "hand_data/card.h"
#include "hand_data/hand.h"
#include "hand_data/pot.h"
#include "hand_data/stage.h"
#include "round_view/action_history.h"
#include <vector>


using namespace std;

/**
 * AllPlayersData stores per-player data in separate vectors.
 */
struct AllPlayersData {
    vector<int> initial_stack;
    vector<int> stack;
    vector<bool> folded;
    vector<bool> allin;
    vector<Hand> hand;

    void init(const vector<int>& player_stacks) {
        initial_stack = player_stacks;
        stack = player_stacks;
        folded.assign(player_stacks.size(), false);
        allin.assign(player_stacks.size(), false);
        hand.assign(player_stacks.size(), Hand(Card::NOT_SET, Card::NOT_SET));
    }
};


/**
 * RoundData holds the full mutable state for a single round.
 * This is data-only: views operate on it but no methods live here.
 */
struct BetResult {
    BetType bet_type;
    int bet_value;
    int player_stage_bet;
    int new_stack;
};

struct RoundData {
    Stage stage_;
    int n_players_;
    int n_players_not_folded_;

    int small_blind_;
    int big_blind_;

    AllPlayersData players_data_;
    int effective_allin_total_bet_size_;

    vector<Pot<>> winning_pots_;
    vector<int> hand_ranks_;

    int small_blind_idx_;
    int big_blind_idx_;
    int current_player_idx_;
    int end_player_idx_;
    int last_possible_raiser_idx_;
    bool only_call_possible_;
    
    int to_call_;
    int min_raise_to_;
    bool need_small_blind_;
    bool need_big_blind_;

    vector<int> current_round_player_bets_;
    vector<int> prev_rounds_player_bets_;
    vector<int> total_player_bets_;
    // AllPlayersRoundActions all_players_round_actions_;
    // RoundActions round_actions_history_;
    RoundActions voluntary_action_history_;
    /// Same layout as `voluntary_action_history_`: seat index for each voluntary action
    RoundActions voluntary_action_history_player_idx_;

    vector<uint8_t> community_cards_;
    int n_hands_dealt_;
};
