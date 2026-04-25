#pragma once

#include "round_view/abstract_round_data_view.h"
#include "round_view/bet_view.h"
#include "round_view/cards_view.h"
#include "round_view/turn_order_view.h"
#include <array>
#include <cstdint>
#include <vector>


using namespace std;

class RoundView : public AbstractRoundDataView {
public:
    double chipsToBB(int chips) const;
    double chipsToBB(double chips) const;

    explicit RoundView(RoundData& round_data);
    void bind(RoundData& round_data);

    void initRoundData(
        const std::vector<int>& player_stacks,
        int small_blind,
        int big_blind
    );

    int getCurrentPlayerStackChips() const;
    int getBigBlindValue() const;
    int getSmallBlindValue() const;
    int getSmallBlindPlayerIdx() const;
    int getBigBlindPlayerIdx() const;
    int getNumberOfPlayers() const;
    // Important note:
    // if the current state of the game is that all bets of a stage have been posted,
    // but the card for the next stage has not been dealt yet, 
    // the current stage is still the old stage, not the new stage
    Stage getCurrentStage() const;

    int getValueToCall() const;
    int getCurrentPlayerValueToCall() const;
    int getMinRaiseTo() const;
    int getCurrentPlayerMinRaisePutIn() const;
    bool onlyCallOrFold() const;

    bool canBet(int player_idx) const;
    bool blindsPosted() const;
    bool needSmallBlind() const;
    bool needBigBlind() const;
    bool currentPlayerFacingRaise() const;

    void postBlinds();
    BetResult postSmallBlind();
    BetResult postBigBlind();

    void advanceToFlop(int card1, int card2, int card3);
    void advanceToTurn(int card);
    void advanceToRiver(int card);
    void advanceToShowdown();

    int getCurrentPlayerIdx() const;
    BetResult collectBet(int increment);
    BetType decideCurrentPlayerBetType(int increment) const;

    void dealPlayerHands(const vector<Hand>& hands);
    void dealPlayerHand(int player_idx, const Hand& hand);
    bool allHandsDealt() const;

    bool stageFinished() const;
    const vector<uint8_t>& getCommunityCards() const;
    const vector<Hand>& getHands() const;
    array<uint8_t, 3> getFlop() const;
    uint8_t getTurn() const;
    uint8_t getRiver() const;

    const Hand& getPlayerHand(int player_idx) const;
    int getPlayerStackChips(int player_idx) const;
    int getPlayerInitialStackChips(int player_idx) const;
    int getPlayerBetChipsCurrentStage(int player_idx) const; // total bet in the current stage
    double getPlayerBetBBCurrentStage(int player_idx) const;
    const vector<int>& getPlayerBetsChipsCurrentStage() const;
    const vector<int>& getPlayerBetsChipsTotal() const;
    vector<double> getPlayerBetsBBCurrentStage() const;
    vector<double> getPlayerBetsBBTotal() const;

    // const AllPlayersRoundActions& getAllPlayersRoundActions() const;
    // const RoundActions& getRoundActionsHistory() const;
    const RoundActions& getVoluntaryActionHistory() const;
    const RoundActions& getVoluntaryActionHistoryPlayerIdx() const;

    const Hand& getCurrentPlayerHand() const;
    int getCurrentPlayerCurrentStageBet() const;
    int getNumberOfPlayersNotFolded() const;
    
    int getTotalPotChips() const;
    double getTotalPotBB() const;

    vector<Pot<int>> getPotsChips() const;
    vector<Pot<double>> getPotsBB() const;
    vector<Pot<int>> getPotsChipsBeforeCurrentStage() const;
    vector<Pot<double>> getPotsBBBeforeCurrentStage() const;

    vector<PotEquity> getPotsEquity() const;
    vector<double> getExpectedStack() const;
    vector<double> getExpectedStackBBChange() const;
    vector<double> getExpectedStackChipsChange() const;

    bool roundFinished() const;
    bool areWinningsDistributed() const;
    void distributeWinnings();
    vector<Pot<int>> getWinningsPotsChips() const;
    vector<Pot<double>> getWinningsPotsBB() const;

    vector<int> getHandRanks() const;
    const vector<int>& getPlayerStacks() const;
    const vector<int>& getPlayerInitialStacks() const;

    bool hasPlayerFolded(int player_idx) const;
    vector<bool> havePlayersFolded() const;
    vector<int> getPlayersNotFolded() const;
    bool allActivePlayersAreAllin() const;
    int getEffectiveAllInTotalBetSize() const;
    int getCurrentPlayerEffectiveStack() const;

private:
    void advanceToNextStage();

    vector<Pot<double>> potsChipsToBB(const vector<Pot<int>>& pots) const;
    vector<double> chipsVectorToBB(const vector<int>& chips) const;

    CardsView cards_view_;
    BetView bet_view_;
    TurnOrderView turn_order_view_;
};
