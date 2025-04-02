#ifndef GAME_MODEL_GAMEEVENTS_H
#define GAME_MODEL_GAMEEVENTS_H

#include <boost/signals2.hpp>
#include <vector>
#include <unordered_map>
#include "game_model/hand_data/Hand.h"
#include "game_model/SimplePokerGame.h"
#include "game_model/Combination.h"
#include "game_model/GameData.h"
#include "game_model/hand_data/BetType.h"


using namespace boost::signals2;



// Game state signals
// signals to be sent to the game object
using LaunchGameSignal = signal<void()>;
using StopGameSignal = signal<void()>;
using StartNextHandSignal = signal<void()>;  

// signals to be sent by the game object
using GameStartSignal = \
    signal<void(
        const vector<string>& player_names,
        const vector<int>& player_stacks,
        int small_blind, int big_blind
    )>;
using GameEndSignal = \


    signal<void(
        const vector<string>& player_names,
        const vector<int>& player_stacks
    )>;
using HandStartSignal = \
    signal<void(
        const vector<string>& player_names,
        const vector<int>& player_stacks
    )>;
using HandEndSignal = \
    signal<void(
        const vector<string>& names,
        const vector<int>& stacks,
        const vector<SPot>& winning_pots
    )>;
using PreflopStartSignal = signal<void()>;
using PreflopEndSignal = signal<void(const vector<SPot>& pots)>;
using FlopStartSignal = \
    signal<void(int card1, int card2, int card3)>;
using FlopEndSignal = signal<void(const vector<SPot>& pots)>;
using TurnStartSignal = signal<void(int card)>;
using TurnEndSignal = signal<void(const vector<SPot>& pots)>;
using RiverStartSignal = signal<void(int card)>;
using RiverEndSignal = signal<void(const vector<SPot>& pots)>;
using ShowdownSignal = signal<void(
    const vector<int>& community_cards,
    const vector<string>& player_names,
    const vector<Hand>& player_hands
)>;

using PlayerHandDealtSignal = \
    signal<void(const string& player_name, const Hand& cards)>;

// Player action signals
// Sent to the player by the game
using PlayerBetTurnSignal = signal<void(
    const string& player_name, int total_stage_bet, int to_call, int min_raise, int player_stack
)>;
using PlayerIllegalBetValueSignal = signal<void(
    int attempted_bet,
    int total_stage_bet,
    int to_call, int min_raise, int player_stack
)>;
using PlayerIllegalBetOrderSignal = \
    signal<void(const string& player_name, const string& expected_player_name)>;
using PlayerBetAcceptedSignal = \
    signal<void(const string& player_name, BetType bet_type, int current_bet, int total_stage_bet, int new_stack)>;
// Sent by the player to the game
using PlayerBetMadeSignal = signal<void(const string& player_name, int amount)>;


struct PlayerEvents {
    PlayerHandDealtSignal on_hand_dealt;
    PlayerBetTurnSignal on_bet_turn;
    PlayerIllegalBetValueSignal on_illegal_bet_value;
    PlayerIllegalBetOrderSignal on_illegal_bet_order;
    PlayerBetAcceptedSignal on_bet_accepted;
};

struct GameEvents {
    unordered_map<string, PlayerEvents> player_events;
    GameStartSignal on_game_start;
    GameEndSignal on_game_end;
    HandStartSignal on_hand_start;
    HandEndSignal on_hand_end;
    PreflopStartSignal on_preflop_start;
    PreflopEndSignal on_preflop_end;
    FlopStartSignal on_flop_start;
    FlopEndSignal on_flop_end;
    TurnStartSignal on_turn_start;
    TurnEndSignal on_turn_end;
    RiverStartSignal on_river_start;
    RiverEndSignal on_river_end;
    ShowdownSignal on_showdown;
};


#endif  // GAME_MODEL_GAMEEVENTS_H