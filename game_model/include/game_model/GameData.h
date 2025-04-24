#ifndef GAME_MODEL_GAMEDATA_H
#define GAME_MODEL_GAMEDATA_H

#include "game_model/hand_data/HandData.h"
#include "game_model/Dealer.h"
#include "game_model/SPot.h"
#include <vector>
#include <string>
#include <memory>
#include <unordered_map>
#include <list>

using namespace std;


/**
 * GameData class holds the data related to different hands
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

    void initHandData();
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

    bool handFinished();

    vector<SPot> finalizeCurrentHandStacks();
    void preparePlayersForNextHand();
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
    unique_ptr<HandData> hand_data;
};

#endif  // GAME_MODEL_GAMEDATA_H