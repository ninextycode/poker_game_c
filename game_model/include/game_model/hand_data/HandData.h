#pragma once

#include "game_model/hand_data/BetCollector.h"
#include "game_model/hand_data/BetValidator.h"
#include "game_model/hand_data/ActionTurnTracker.h"
#include "game_model/hand_data/GameCards.h"
#include "game_model/hand_data/Card.h"
#include "game_model/hand_data/Stage.h"
#include "game_model/hand_data/BetType.h"
#include <vector>



/**
 * PlayerState struct consolidates all player-related data for better data locality
 */
struct PlayerState {
    int stack;
    bool folded;
    bool allin;
    Hand hand;
    
    PlayerState(int initial_stack) 
        : stack(initial_stack),
        folded(false),
        allin(false),
        hand({-1, -1}) 
    {}
};


/**
 * HandData class holds the data related to a single hand of the game.
 * It keeps track of the players' bets, order of betting and the game cards.
 * It's functionality is limited to a single hand.
 * It should be created at the start of a hand and destroyed at the end.
 */
struct BetResult {
    BetType bet_type;
    int current_bet;
    int total_stage_bet;
    int new_stack;
};

class HandData {
public:
    HandData(
        const vector<int>& player_stacks,
        int small_blind, int big_blind
    );
    HandData(const HandData& other);
    ~HandData();

    bool canBet(int player_idx);

    void postBlinds();
    BetResult postSmallBlind();
    BetResult postBigBlind();
    void advanceToFlop(int card1, int card2, int card3);
    void advanceToTurn(int card);
    void advanceToRiver(int card);
    void advanceToShowdown();
    
    Stage getCurrentStage();
    int getValueToCall();
    int getMinRaise();

    int getCurrentPlayerIdx();

    BetResult collectBet(int amount);

    void dealPlayerHands(const vector<Hand>& hands);
    void dealPlayerHands(int player_idx, const Hand& hand);
    
    bool stageFinished();
    const vector<int>& getCommunityCards() const;
    const vector<Hand>& getHands() const;
    array<int, 3> getFlop();
    int getTurn();
    int getRiver();

    Hand getPlayerHand(int player_idx);
    int getPlayerStack(int player_idx);
    int getCurrentStageBet(int player_idx);

    vector<Pot> getPots();
    vector<PotEquity> getPotsEquity();
    vector<double> getEV();
    vector<Pot> getPotsBeforeCurrentStage();
    bool handFinished();
    void calculateWinnings();
    vector<Pot> getWinningsPots();
    vector<int> getHandRanks();
    vector<int> getFinalPlayerStacks();

    friend class ActionTurnTracker;
    friend class BetValidator;
    friend class BetCollector;
    friend class GameCards;

private:
    void advanceToNextStage();

    Stage stage;
    int n_players;
    int n_players_not_folded;

    int small_blind;
    int big_blind;

    vector<PlayerState> players;

    vector<Pot> winning_pots;
    vector<int> hand_ranks;

    ActionTurnTracker action_turn_tracker;
    BetValidator bet_validator;
    BetCollector bet_collector;
    GameCards game_cards;
};