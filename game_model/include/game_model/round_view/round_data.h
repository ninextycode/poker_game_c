#pragma once

#include "game_model/hand_data/bet_type.h"
#include "game_model/hand_data/hand.h"
#include "game_model/hand_data/pot.h"
#include "game_model/hand_data/stage.h"
#include <vector>


using namespace std;

/**
 * PlayerState struct consolidates all player-related data for better data locality.
 */
struct PlayerState {
    int initial_stack;
    int stack;
    bool folded;
    bool allin;
    Hand hand;

    PlayerState(int initial_stack)
        : initial_stack(initial_stack),
          stack(initial_stack),
          folded(false),
          allin(false),
          hand({-1, -1})
    {}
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

    vector<PlayerState> players_;
    int effective_allin_total_bet_size_;

    vector<Pot> winning_pots_;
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

    vector<int> community_cards_;
    int n_hands_dealt_;
};
