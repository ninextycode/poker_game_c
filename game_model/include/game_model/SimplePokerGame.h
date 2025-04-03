#ifndef GAME_MODEL_GAME_H
#define GAME_MODEL_GAME_H


#include "game_model/GameData.h"
#include "game_model/GameEvents.h"
#include "memory.h"
#include <condition_variable>
#include <mutex>
#include <boost/signals2.hpp>
#include <vector>
#include <iostream>
#include <string>
#include "interface/IPlayer.h"
#include "interface/IObserver.h"


using namespace std;



class SimplePokerGame {
public:
    SimplePokerGame(
        vector<int> player_stacks, 
        vector<shared_ptr<IPlayer>> players,
        int small_blind, int big_blind,
        vector<shared_ptr<IObserver>> observers = {},
        shared_ptr<IDealer> dealer = nullptr
    );

    shared_ptr<LaunchGameSignal> getLaunchGameSignal();
    shared_ptr<StopGameSignal> getStopGameSignal();
    shared_ptr<StartNextHandSignal> getNextHandSignal();

    bool gameFinished();
    bool isGameActive() { return !game_stopped; }

    int getNActivePlayers();
    const vector<string>& getActivePlayerNames();
    vector<int> getActivePlayerStacks();

protected:
    // make this methods virtual to allow python version to release GIL
    virtual void waitForDecisionConditionVariable(); 

private: 
    void registerGameControlHandlers();
    void registerObserverEventHandlers();
    void registerPlayerEventHandlers();
    void registerPlayerActionGameHandlers();

    void onGameLaunched();
    void onGameStopped();
    void onStartNextHand();
    void startHand();

    void doPreFlop();
    void doSmallBlind();
    void doBigBlind();
    void doDealHands();
    void doFlop();
    void doTurn();
    void doRiver();
    void doShowdown();
    void collectStageBets();
    void processHandFinish();
    bool tryProcessHandFinish();

    void waitForPlayerDecision(const string& player_name);
    void handlePlayerDecision(const string& player_name, int bet_amount);

    unique_ptr<GameData> game_data;
    vector<shared_ptr<IPlayer>> players;
    vector<shared_ptr<IObserver>> observers;
    GameEvents game_events;

    shared_ptr<LaunchGameSignal> launch_game_signal;
    shared_ptr<StopGameSignal> stop_game_signal;
    shared_ptr<StartNextHandSignal> start_next_hand_signal;

    bool waiting_for_decision_;
    condition_variable_any decision_cv_;
    std::recursive_mutex decision_mutex_;

    bool game_stopped;
};

#endif // GAME_MODEL_GAME_H
