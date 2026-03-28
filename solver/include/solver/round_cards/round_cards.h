#pragma once

#include "hand_data/hand.h"
#include "hand_data/stage.h"
#include <array>
#include <cstdint>
#include <random>
#include <vector>
#include <optional>

using namespace std;


struct StageIndependentCanonicalCards {
    array<uint8_t, 2> canonical_hand;
    optional<array<uint8_t, 5>> canonical_flop;
    optional<array<uint8_t, 6>> canonical_turn;
    optional<array<uint8_t, 7>> canonical_river;
};

struct StageDependentCanonicalCards {
    array<uint8_t, 2> canonical_hand;
    optional<array<uint8_t, 5>> canonical_flop;
    optional<array<uint8_t, 6>> canonical_turn;
    optional<array<uint8_t, 7>> canonical_river;
};

class RoundCards {
    public:
        RoundCards(int n_players);

        /** Reseeds the RNG used by sampleRandomCards(). */
        void seed(uint64_t s);

        void sampleRandomCards();

        void updateCards(
            const vector<Hand>& hands,
            const array<uint8_t, 5>& community_cards
        );

        void reset();
        void setHands(const vector<Hand>& hands);
        void setFlop(const array<uint8_t, 3>& flop);
        void setTurn(uint8_t turn);
        void setRiver(uint8_t river);

        vector<uint8_t> getCards(Stage stage, int player_idx) const;
        const Hand& getPlayerHand(int player_idx) const;
        vector<uint8_t> getCommunityCards(Stage stage) const;
        const array<uint8_t, 5>& getCommunityCards() const;

        const vector<Hand>& getPlayerHands() const;

        const Hand& getCanonicalHandPreflop(int player_idx) const;

        const array<uint8_t, 5>& getStageIndependentCanonicalFlop(int player_idx) const;
        const array<uint8_t, 6>& getStageIndependentCanonicalTurn(int player_idx) const;
        const array<uint8_t, 7>& getStageIndependentCanonicalRiver(int player_idx) const;

        const array<uint8_t, 5>& getStageDependentCanonicalFlop(int player_idx) const;
        const array<uint8_t, 6>& getStageDependentCanonicalTurn(int player_idx) const;
        const array<uint8_t, 7>& getStageDependentCanonicalRiver(int player_idx) const;
    
        int getNumberOfPlayers() const { return n_players_; }

    private:
        int n_players_;
        array<uint8_t, 5> community_cards_;
        vector<Hand> player_hands_;

        vector<Hand> canonical_hands_preflop_;
        vector<array<uint8_t, 5>> stage_indep_canonical_flop_;
        vector<array<uint8_t, 6>> stage_indep_canonical_turn_;
        vector<array<uint8_t, 7>> stage_indep_canonical_river_;
        vector<array<uint8_t, 5>> stage_dep_canonical_flop_;
        vector<array<uint8_t, 6>> stage_dep_canonical_turn_;
        vector<array<uint8_t, 7>> stage_dep_canonical_river_;

        array<uint8_t*, 4> stageIndependentCanonicalPointers(int player_idx);
        array<uint8_t*, 4> stageDependentCanonicalPointers(int player_idx);

        void resetCanonicalStorage();
        void recomputeCanonicalPreflop();
        void recomputeCanonicalPostflop(Stage stage);

        bool flopIsSet() const;
        bool handsAreSet() const;
        bool turnCardIsSet() const;
        bool riverCardIsSet() const;

        mt19937 rng_;
};
    