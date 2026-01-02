#pragma once

#include "game_model/round_view/BetsView.h"
#include "game_model/round_view/CardsView.h"
#include "game_model/round_view/RoundData.h"
#include "game_model/round_view/StreetView.h"
#include "game_model/round_view/TurnOrderView.h"
#include <array>
#include <vector>


using namespace std;

class RoundView {
public:
    explicit RoundView(RoundData& round_data);

    RoundData& data();
    const RoundData& data() const;

    int getCurrentPlayerStack() const;
    int getBigBlindValue() const;
    int getSmallBlindValue() const;
    int getNumberOfPlayers() const;
    Stage getCurrentStage() const;

    int getValueToCall() const;
    int getCurrentPlayerValueToCall() const;
    int getMinRaiseTo() const;
    int getCurrentPlayerMinRaiseBy() const;
    bool onlyCallOrFold() const;

    bool canBet(int player_idx) const;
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

    Hand getPlayerHand(int player_idx) const;
    int getPlayerStack(int player_idx) const;
    int getPlayerInitialStack(int player_idx) const;
    int getCurrentStageBet(int player_idx) const;
    const vector<int>& getPlayerBets() const;

    Hand getCurrentPlayerHand() const;
    int getCurrentPlayerCurrentStageBet() const;

    vector<Pot> getPots() const;
    vector<Pot> getPotsBeforeCurrentStage() const;
    vector<PotEquity> getPotsEquity() const;
    vector<double> getEV() const;

    bool roundFinished() const;
    void calculateWinnings();
    vector<Pot> getWinningsPots() const;
    vector<int> getHandRanks() const;
    vector<int> getPlayerStacks() const;
    vector<int> getPlayerInitialStacks() const;

    bool hasPlayerFolded(int player_idx) const;
    vector<bool> havePlayersFolded() const;
    bool allActivePlayersAreAllin() const;

private:
    void advanceToNextStage();

    RoundData& round_data_;

    CardsView cards_view_;
    BetsView bets_view_;
    TurnOrderView turn_order_view_;
    StreetView street_view_;
};

