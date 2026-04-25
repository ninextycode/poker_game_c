#pragma once

#include "hand_data/card.h"
#include "hand_data/hand.h"
#include "hand_data/stage.h"
#include "solver/misc_utils/alive_players_idx.h"
#include "solver/mixed_cards_node/mc_live_cards_helper.h"
#include "solver/round_cards/player_round_cards.h"
#include "solver/shared_data/player_equity_store.h"

#include <array>
#include <cstdint>
#include <vector>

using namespace std;


namespace mixed_cards {

class CardsDataView;


class CardsData {
    friend class CardsDataView;

public:
    explicit CardsData(
        int n_players,
        const vector<int>& dead_players,
        array<uint8_t, 3> flop
    );

    void setAllHands(vector<Hand> hands);
    void setAliveHands(vector<Hand> hands);

    const Hand& getHand(int player_index) const;
    const Hand& getAliveHand(int alive_idx) const;
    vector<Hand> getAllHands() const;

    const vector<uint8_t>& getFlop() const;
    const array<bool, 52>& getDeadCardsMask() const;

    int getNumberOfLiveCards(Stage stage) const;
    int getNumberOfTurns() const;
    int getNumberOfRivers() const;

    uint8_t getCardByLiveIndex(
        uint8_t turn_live_index,
        uint8_t river_live_index = Card::NOT_SET
    ) const;
    uint8_t getTurn(uint8_t turn_live_index) const;
    uint8_t getRiver(uint8_t turn_live_index, uint8_t river_live_index) const;

    vector<double> getEquity(
        const vector<int>& players,
        uint8_t turn_live_index = Card::NOT_SET,
        uint8_t river_live_index = Card::NOT_SET
    );

    const vector<uint8_t>& getCanonicalHand(int player_index) const;

    uint64_t getCanonicalHandId(int player_index) const;

    const vector<uint8_t>& getStageIndepCanonicalCards(
        int player_index,
        uint8_t turn_live_index = Card::NOT_SET,
        uint8_t river_live_index = Card::NOT_SET
    ) const;

    const vector<uint8_t>& getStageDepCanonicalCards(
        int player_index,
        uint8_t turn_live_index = Card::NOT_SET,
        uint8_t river_live_index = Card::NOT_SET
    ) const;

    uint64_t getStateIndepId(
        int player_index,
        uint8_t turn_live_index = Card::NOT_SET,
        uint8_t river_live_index = Card::NOT_SET
    ) const;

    uint64_t getStateDepId(
        int player_index,
        uint8_t turn_live_index = Card::NOT_SET,
        uint8_t river_live_index = Card::NOT_SET
    ) const;

private:
    const PlayerStageCanonicalCards& getCanonicalCardsData(
        int player_index,
        uint8_t turn_live_index,
        uint8_t river_live_index
    ) const;

    void initPlayerEquityStores();
    void initRoundCardsStores();

    vector<Hand> sampled_hands_;

    int n_players_;
    AlivePlayersIdx alive_players_idx_;

    LiveCardsHelper live_cards_helper_;

    PlayerEquityStore player_flop_equity_store_;
    vector<PlayerEquityStore> alive_player_turn_equity_stores_;
    vector<PlayerEquityStore> alive_player_river_equity_stores_;

    vector<PlayerStageCanonicalCards> player_preflop_canonical_cards_;
    vector<PlayerStageCanonicalCards> player_flop_canonical_cards_;
    vector<vector<PlayerStageCanonicalCards>> alive_player_turn_canonical_cards_;
    vector<vector<PlayerStageCanonicalCards>> alive_player_river_canonical_cards_;
};


class CardsDataView {
public:
    explicit CardsDataView(
        const CardsData& cards_data,
        int player_index,
        Stage stage,
        uint8_t turn_live_index = Card::NOT_SET,
        uint8_t river_live_index = Card::NOT_SET
    );

    const Hand& getHand() const;
    vector<uint8_t> getCommunityCards(Stage stage) const;
    vector<uint8_t> getCommunityCards() const;

    Stage getStage() const;
    int getPlayerIndex() const;
    uint8_t getTurnLiveIndex() const { return turn_live_index_; }
    uint8_t getRiverLiveIndex() const { return river_live_index_; }

    const vector<uint8_t>& getStageIndepCanonicalCards(Stage stage) const;
    const vector<uint8_t>& getStageDepCanonicalCards(Stage stage) const;

    uint64_t getStageIndepCanonicalId(Stage stage) const;
    uint64_t getStageDepCanonicalId(Stage stage) const;
    
private:
    void raiseOnInvalidStage(Stage stage) const;
    void raiseOnInvalidLiveIndex(Stage stage, uint8_t turn_live_index, uint8_t river_live_index) const;

    const CardsData& cards_data_;
    int player_index_;
    Stage stage_;
    uint8_t turn_live_index_;
    uint8_t river_live_index_;
};

}  // namespace mixed_cards
