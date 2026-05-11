#pragma once

#include "hand_data/card.h"
#include "hand_data/hand.h"
#include "solver/mixed_cards_node/mc_live_cards_helper.h"
#include "solver/round_cards/player_round_cards.h"
#include "solver/straregy_key/cards_cluster_map.h"
#include "solver/straregy_key/cluster_cards_key.h"

#include <array>
#include <cstdint>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

using namespace std;


namespace mixed_cards {

/*
Class to store cards data for the case where we fix a single exploiter whith a sampled hand
and other players have hand ranges
*/

/*
outdated

class RangeCardsData {
    // here we do not store the mapping between the original player index (seat)
    // and the alive player index
    // we are only interested in the hands in relation to the exploiter sampled hand

    friend class RangeCardsDataView;
    friend class ExploitChanceNode;

public:
    using PlayerEquityMap = unordered_map<vector<Hand>, float, HandVectorHash>;
    using PlayerCanonicalMap = unordered_map<Hand, PlayerStageCanonicalCards, HandHash>;
    using RangeMask = array<bool, 1326>;

    explicit RangeCardsData(
        vector<RangeMask> range_masks,
        array<uint8_t, 3> flop
    );

    void setSampledHand(Hand hand);

    const Hand& getSampledHand() const;
    
    const vector<uint8_t>& getFlop() const;
    
    int getNumberOfTurns() const;
    
    int getNumberOfRivers() const;

    uint8_t getCardByLiveIndex(
        uint8_t turn_live_index,
        uint8_t river_live_index
    ) const;
    
    uint8_t getTurn(uint8_t turn_live_index) const;
    
    uint8_t getRiver(
        uint8_t turn_live_index,
        uint8_t river_live_index
    ) const;

    double getSampledHandPlayerEquity(
        vector<Hand> opponent_hands,
        uint8_t turn_live_index = Card::NOT_SET,
        uint8_t river_live_index = Card::NOT_SET
    );

    const vector<uint8_t>& getSampledCanonicalHand() const;
    uint64_t getSampledPreflopClusterMapKey() const;

    const vector<uint8_t>& getCanonicalHand(const Hand& hand) const;
    uint64_t getPreflopClusterMapKey(const Hand& hand) const;

    const vector<uint8_t>& getSampledStageIndepCanonicalCards(
        uint8_t turn_live_index = Card::NOT_SET,
        uint8_t river_live_index = Card::NOT_SET
    ) const;

    const vector<uint8_t>& getSampledStageDepCanonicalCards(
        uint8_t turn_live_index = Card::NOT_SET,
        uint8_t river_live_index = Card::NOT_SET
    ) const;

    uint64_t getSampledClusterMapKey(
        uint8_t turn_live_index = Card::NOT_SET,
        uint8_t river_live_index = Card::NOT_SET
    ) const;

    const vector<uint8_t>& getStageIndepCanonicalCards(
        const Hand& hand,
        uint8_t turn_live_index = Card::NOT_SET,
        uint8_t river_live_index = Card::NOT_SET
    ) const;

    const vector<uint8_t>& getStageDepCanonicalCards(
        const Hand& hand,
        uint8_t turn_live_index = Card::NOT_SET,
        uint8_t river_live_index = Card::NOT_SET
    ) const;

    uint64_t getClusterMapKey(
        const Hand& hand,
        uint8_t turn_live_index = Card::NOT_SET,
        uint8_t river_live_index = Card::NOT_SET
    ) const;

private:
    const PlayerStageCanonicalCards& getCanonicalCardsData(
        const Hand& hand,
        uint8_t turn_live_index,
        uint8_t river_live_index
    ) const;

    void initLiveRangeHands();
    void initPlayerEquityStores();
    void initPlayerEquityStoresForOpponentSet(const vector<int>& opponent_set);
    void initRoundCardsStores();

    struct OpponentEnumContext;
    void recordEquityForCombination(OpponentEnumContext& ctx);
    void enumerateOpponentHands(OpponentEnumContext& ctx, int opp_idx);

    Hand sampled_hand_;
    vector<RangeMask> range_masks_;
    vector<vector<Hand>> live_range_hands_;

    LiveCardsHelper live_cards_helper_;

    // map from the (sorted) opponent hands to the equity of the sampled hand against them
    PlayerEquityMap sampled_player_flop_equity_map_;
    vector<PlayerEquityMap> sampled_player_turn_equity_map_;
    vector<PlayerEquityMap> sampled_player_river_equity_map_;

    PlayerCanonicalMap preflop_canonical_cards_;
    PlayerCanonicalMap flop_canonical_cards_;
    vector<PlayerCanonicalMap> turn_canonical_cards_;
    vector<PlayerCanonicalMap> river_canonical_cards_;
};


class ARangeCardsDataView {
public:
    explicit ARangeCardsDataView(
        const RangeCardsData& range_cards_data,
        int player_index,
        Stage stage,
        uint8_t turn_live_index = Card::NOT_SET,
        uint8_t river_live_index = Card::NOT_SET
    );

    Stage getStage() const;
    int getPlayerIndex() const;
    uint8_t getTurnLiveIndex() const;
    uint8_t getRiverLiveIndex() const;

    vector<uint8_t> getCommunityCards(Stage stage) const;
    vector<uint8_t> getCommunityCards() const;

protected:
    void raiseOnInvalidStage(Stage stage) const;
    void raiseOnInvalidLiveIndex(
        Stage stage,
        uint8_t turn_live_index,
        uint8_t river_live_index
    ) const;

    const RangeCardsData& range_cards_data_;
    int player_index_;
    Stage stage_;
    uint8_t turn_live_index_;
    uint8_t river_live_index_;
};



class ExploiterCardsDataView : public ARangeCardsDataView {
public:
    explicit ExploiterCardsDataView(
        const RangeCardsData& range_cards_data,
        int player_index,
        Stage stage,
        uint8_t turn_live_index = Card::NOT_SET,
        uint8_t river_live_index = Card::NOT_SET
    );

    const Hand& getHand() const;
    const vector<uint8_t>& getStageIndepCanonicalCards(Stage stage) const;
    const vector<uint8_t>& getStageDepCanonicalCards(Stage stage) const;

    uint64_t getClusterMapKey(Stage stage) const;
};


class RangeCardsDataView : public ARangeCardsDataView {
public:
    explicit RangeCardsDataView(
        const RangeCardsData& range_cards_data,
        int player_index,
        Stage stage,
        uint8_t turn_live_index = Card::NOT_SET,
        uint8_t river_live_index = Card::NOT_SET
    );

    const vector<uint8_t>& getStageIndepCanonicalCards(const Hand& hand, Stage stage) const;
    const vector<uint8_t>& getStageDepCanonicalCards(const Hand& hand, Stage stage) const;

    uint64_t getClusterMapKey(const Hand& hand, Stage stage) const;
};
*/


class ClusterCardsKeyMap {
public:
    ClusterCardsKeyMap(
        shared_ptr<const CardsClusterMap> cards_cluster_map
    );

    const ClusterCardsKey& getClusterCardsKey(
        const Hand& hand,
        const vector<uint8_t>& community_cards
    );

private:
    /** `getCardsFormId` on observed hole+board → cached `getCardsFormId` after STAGE_DEPENDENT canon (not `cardsToKey`). */
    static uint64_t sdCanonIdFromCards(
        vector<uint8_t> cards,
        mutex& raw_to_sd_mu,
        unordered_map<uint64_t, uint64_t>& raw_id_to_sd_canon_id
    );

    uint64_t getFlopSdCanonId(const Hand& hand, const vector<uint8_t>& flop);
    uint64_t getTurnSdCanonId(const Hand& hand, const vector<uint8_t>& turn);
    uint64_t getRiverSdCanonId(const Hand& hand, const vector<uint8_t>& river);

    const ClusterCardsKey& getFlopClusterCardsKey(uint64_t flop_sd_canon_id);
    const ClusterCardsKey& getTurnClusterCardsKey(uint64_t turn_sd_canon_id);
    const ClusterCardsKey& getRiverClusterCardsKey(uint64_t river_sd_canon_id);

    shared_ptr<const CardsClusterMap> cards_cluster_map_;

    mutex flop_key_mu_;
    mutex turn_key_mu_;
    mutex river_key_mu_;

    mutex flop_raw_to_sd_mu_;
    mutex turn_raw_to_sd_mu_;
    mutex river_raw_to_sd_mu_;

    unordered_map<uint64_t, uint64_t> flop_raw_id_to_sd_canon_id_;
    unordered_map<uint64_t, uint64_t> turn_raw_id_to_sd_canon_id_;
    unordered_map<uint64_t, uint64_t> river_raw_id_to_sd_canon_id_;

    unordered_map<uint64_t, ClusterCardsKey> flop_sd_canon_id_to_cluster_key_;
    unordered_map<uint64_t, ClusterCardsKey> turn_sd_canon_id_to_cluster_key_;
    unordered_map<uint64_t, ClusterCardsKey> river_sd_canon_id_to_cluster_key_;

};


class IEquityMap {
public:
    virtual ~IEquityMap() = default;

    virtual double calculateEquityFirstPlayer(
        const Hand& first_player,
        const vector<Hand>& opponents,
        const vector<uint8_t>& community_cards
    ) = 0;
};


class TwoPlayerEquityMap : public IEquityMap {
public:
    TwoPlayerEquityMap() = default;

    double calculateEquityFirstPlayer(
        const Hand& first_player,
        const vector<Hand>& opponents,
        const vector<uint8_t>& community_cards
    ) override;

private:
    mutex equity_map_mutex_;
    unordered_map<uint64_t, double> state_indep_to_first_equity_;
};

}  // namespace mixed_cards
