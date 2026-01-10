#pragma once

#include "game_model/round_view/round.h"
#include "game_model/dealer.h"
#include "game_model/s_pot.h"
#include <vector>
#include <string>
#include <memory>
#include <unordered_map>
#include <list>

using namespace std;


/**
 * GameData class holds the data related to different rounds
 * of the same game.
 * It shares stacks of players and their identities.
 * It keeps track of the dealer and blinds positions.
 */
class GameData {
public:
    GameData(
        const vector<int>& player_initial_stacks,
        int small_blind, int big_blind,
        const vector<string>& player_names = {},
        shared_ptr<IDealer> dealer = make_shared<SimpleDealer>()
    );

    virtual ~GameData() {};

    const vector<string>& getActivePlayerNames();
    vector<int> getActivePlayerStacks();

    bool hasPlayerFolded(const string& player_name) const;

    void initRoundData();
    void postBlinds();
    BetResult postSmallBlind();
    BetResult postBigBlind();
    void dealPlayerHands();
    bool stageFinished();
    const string& getCurrentPlayer();
    BetResult collectBet(int amount);
    int getValueToCall();
    int getMinRaiseTo();

    Stage getStage();
    Stage advanceToNextStage();
    Stage advanceToFlop();
    Stage advanceToTurn();
    Stage advanceToRiver();
    Stage advanceToShowdown();

    const vector<int>& getCommunityCards() const;
    const vector<Hand>& getHands() const;
    Hand getPlayerHand(const string& player_name);
    int getPlayerStack(const string& player_name);
    int getPlayerCurrentStageBet(const string& player_name);
    vector<SPot> getTotalPots();
    vector<SPot> getPotsBeforeCurrentStage();

    array<int, 3> getFlop();    
    int getTurn();
    int getRiver();
    const vector<int>& getCommunityCards();

    bool roundFinished();

    vector<SPot> finalizeCurrentRoundStacks();
    void preparePlayersForNextRound();
    vector<int> getHandRanks();

    bool gameFinished();

    int getSmallBlind() const;
    int getBigBlind() const;

private:    
    SPot convertPot(const Pot& pot);

    int getNActivePlayers();
    void updatePlayerIndices();

    int small_blind;
    int big_blind;
    unordered_map<string, int> player_stack_map;
    unordered_map<string, int> player_idx_map;
    vector<string> active_player_names;

    shared_ptr<IDealer> dealer;
    unique_ptr<Round> round_data;
};
