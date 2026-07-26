#pragma once

#include "hand_data/hand.h"
#include "hand_data/stage.h"
#include "community_cards.h"
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

using namespace std;

class PlayerStageCanonicalCards {
public:
    PlayerStageCanonicalCards(const Hand& hand, const vector<uint8_t>& community_cards);

    uint64_t getClusterMapKey() const;
    const HandAndCommunityCards& getStageIndepCanonicalCards() const;
    const HandAndCommunityCards& getStageDepCanonicalCards() const;
private:
    uint64_t cluster_map_key_;
    HandAndCommunityCards stage_indep_canonical_cards_;
    optional<HandAndCommunityCards> stage_dep_canonical_cards_;
};



class PlayerRoundCards {
    public:
        static constexpr uint64_t NOT_SET_ID = UINT64_MAX;

        PlayerRoundCards();

        void updateCards(Hand hand, vector<uint8_t> community_cards);

        void reset();
        void setHand(const Hand& hand);
        void setFlop(const array<uint8_t, 3>& flop, bool keep_next_stages = true);
        void setTurn(uint8_t turn, bool keep_next_stages = true);
        void setRiver(uint8_t river);

        const Hand& getHand() const;
        const vector<uint8_t>& getCommunityCards() const;
        CommunityCards getCommunityCards(Stage stage) const;

        const HandAndCommunityCards& getStageIndepCanonicalCards(Stage stage) const;
        const HandAndCommunityCards& getStageDepCanonicalCards(Stage stage) const;
        uint64_t getClusterMapKey(Stage stage) const;

    private:
        Hand hand_;
        vector<uint8_t> community_cards_;

        array<optional<PlayerStageCanonicalCards>, N_STAGES> stage_canonical_cards_;

        void rebuildStageCanonicals();

        bool isHandSet() const;
        bool isFlopSet() const;
        bool isTurnSet() const;
        bool isRiverSet() const;
        bool cardsSetUpToStage(Stage stage) const;
};

