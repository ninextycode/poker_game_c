#pragma once

#include "game_model/hand_data/bet_collector.h"
#include "game_model/hand_data/bet_validator.h"
#include "game_model/hand_data/action_turn_tracker.h"
#include "game_model/hand_data/game_cards.h"
#include "game_model/hand_data/card.h"
#include "game_model/hand_data/stage.h"
#include "game_model/hand_data/bet_type.h"
#include <vector>



/**
 * PlayerState struct consolidates all player-related data for better data locality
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
 * HandData class holds the data related to a single hand of the game.
 * It keeps track of the players' bets, order of betting and the game cards.
 * It's functionality is limited to a single hand.
 * It should be created at the start of a hand and destroyed at the end.
 */
struct BetResult {
    BetType bet_type;
    int bet_value;
    int player_stage_bet;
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

    int getBigBlindValue() const;
    int getSmallBlindValue() const;
    bool blindsPosted() const;
    bool needSmallBlind() const;
    bool needBigBlind() const;

    void postBlinds();
    BetResult postSmallBlind();
    BetResult postBigBlind();
    void advanceToFlop(int card1, int card2, int card3);
    void advanceToTurn(int card);
    void advanceToRiver(int card);
    void advanceToShowdown();
    
    int getValueToCall() const; 
    int getMinRaiseTo() const; 

    int getCurrentPlayerValueToCall() const;
    int getCurrentPlayerMinRaiseBy() const;

    Stage getCurrentStage() const;
    int getCurrentPlayerIdx() const;

    BetResult collectBet(int amount);

    void dealPlayerHands(const vector<Hand>& hands);
    void dealPlayerHand(int player_idx, const Hand& hand);
    bool allHandsDealt() const;
    
    bool stageFinished() const;
    const vector<int>& getCommunityCards() const;
    const vector<Hand>& getHands() const;
    array<int, 3> getFlop() const;
    int getTurn() const;
    int getRiver() const;

    int getNumberOfPlayers() const;
    Hand getPlayerHand(int player_idx) const;
    int getPlayerStack(int player_idx) const;
    int getPlayerInitialStack(int player_idx) const;
    int getCurrentStageBet(int player_idx) const;
    const vector<int>& getPlayerBetsTotal() const;

    int getCurrentPlayerStack() const;
    Hand getCurrentPlayerHand() const;
    int getCurrentPlayerCurrentStageBet() const;

    vector<Pot> getPots() const;
    vector<PotEquity> getPotsEquity() const;
    vector<double> getEV() const;
    vector<Pot> getPotsBeforeCurrentStage() const;
    bool handFinished() const;
    void calculateWinnings();
    vector<Pot> getWinningsPots() const;
    vector<int> getHandRanks() const;
    vector<int> getPlayerStacks() const;
    vector<int> getPlayerInitialStacks() const;

    bool hasPlayerFolded(int player_idx) const;
    vector<bool> havePlayersFolded() const;
    bool allActivePlayersAreAllin();

    friend class ActionTurnTracker;
    friend class BetValidator;
    friend class BetCollector;
    friend class GameCards;

private:
    void advanceToNextStage();

    Stage stage_;
    int n_players_;
    int n_players_not_folded_;

    int small_blind_;
    int big_blind_;

    vector<PlayerState> players_;

    vector<Pot> winning_pots_;
    vector<int> hand_ranks_;

    ActionTurnTracker action_turn_tracker_;
    BetValidator bet_validator_;
    BetCollector bet_collector_;
    GameCards game_cards_;
};