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
    explicit RoundView(RoundData& round_data);
    void bind(RoundData& round_data);

    void initRoundData(
        const std::vector<int>& player_stacks,
        int small_blind,
        int big_blind
    );

    int getCurrentPlayerStack() const;
    int getBigBlindValue() const;
    int getSmallBlindValue() const;
    int getNumberOfPlayers() const;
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
    BetResult collectBet(int amount);
    BetType decideCurrentPlayerBetType(int amount) const;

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
    int getPlayerStack(int player_idx) const;
    int getPlayerInitialStack(int player_idx) const;
    int getPlayerBetCurrentStage(int player_idx) const; // total bet in the current stage
    const vector<int>& getPlayerBetsCurrentStage() const;
    const vector<int>& getPlayerBetsTotal() const;
    // const AllPlayersRoundActions& getAllPlayersRoundActions() const;
    const RoundActions& getRoundActions() const;

    const Hand& getCurrentPlayerHand() const;
    int getCurrentPlayerCurrentStageBet() const;
    int getNumberOfPlayersNotFolded() const;
    
    int getTotalPot() const;
    vector<Pot> getPots() const;
    vector<Pot> getPotsBeforeCurrentStage() const;
    vector<PotEquity> getPotsEquity() const;
    vector<double> getExpectedStack() const;
    vector<double> getExpectedStackChange() const;

    bool roundFinished() const;
    bool areWinningsDistributed() const;
    void distributeWinnings();
    vector<Pot> getWinningsPots() const;
    vector<int> getHandRanks() const;
    const vector<int>& getPlayerStacks() const;
    const vector<int>& getPlayerInitialStacks() const;

    bool hasPlayerFolded(int player_idx) const;
    vector<bool> havePlayersFolded() const;
    bool allActivePlayersAreAllin() const;
    int getEffectiveAllInTotalBetSize() const;
    int getCurrentPlayerEffectiveStack() const;

private:
    void advanceToNextStage();

    CardsView cards_view_;
    BetView bet_view_;
    TurnOrderView turn_order_view_;
};
