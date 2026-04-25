#pragma once

#include "hand_data/hand.h"
#include "hand_data/stage.h"
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

using namespace std;

class PlayerStageCanonicalCards {
public:
    PlayerStageCanonicalCards(const Hand& hand, const vector<uint8_t>& community_cards);

    uint64_t getStageIndepId() const;
    uint64_t getStageDepId() const;
    const vector<uint8_t>& getStageIndepCanonicalCards() const;
    const vector<uint8_t>& getStageDepCanonicalCards() const;
private:
    uint64_t stage_indep_id_;
    uint64_t stage_dep_id_;
    vector<uint8_t> stage_indep_canonical_cards_;
    optional<vector<uint8_t>> stage_dep_canonical_cards_;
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
        vector<uint8_t> getCommunityCards(Stage stage) const;

        const vector<uint8_t>& getStageIndepCanonicalCards(Stage stage) const;
        const vector<uint8_t>& getStageDepCanonicalCards(Stage stage) const;
        uint64_t getStateIndepId(Stage stage) const;
        uint64_t getStateDepId(Stage stage) const;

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

