#pragma once

#include "hand_data/hand.h"
#include "hand_data/stage.h"
#include <array>
#include <filesystem>
#include <vector>
#include <unordered_map>
#include <cstdint>

using namespace std;


class RoundCards {
    public:
        RoundCards(int n_players);
    
        void updateCards(
            const vector<Hand>& hands,
            const array<uint8_t, 5>& community_cards
        );

        vector<uint8_t> getCards(Stage stage, int player_idx) const;
        const vector<uint8_t>& getCanonicalFormCards(Stage stage, int player_idx) const;
        
        const array<uint8_t, 2>& getPlayerHand(int player_idx) const;
        vector<uint8_t> getCommunityCards(Stage stage) const;
    
        int getNumberOfPlayers() const { return n_players_; }
    private:
        int n_players_;
        array<uint8_t, 5> community_cards_;
        vector<array<uint8_t, 2>> player_hands_;

        unordered_map<Stage, vector<vector<uint8_t>>> canonical_cards_map_;
};
    