#pragma once

#include "hand_data/hand.h"
#include "hand_data/stage.h"
#include "solver/misc_utils/alive_players_idx.h"
#include "solver/round_cards/player_round_cards.h"
#include <array>
#include <cstdint>
#include <vector>

using namespace std;


class RoundCards {
    public:
        /**
         * @param dead_players Player indices with no hole cards (e.g. folded preflop). If empty,
         *        every player index 0..n_players-1 is alive.
         */
        RoundCards(int n_players, vector<int> dead_players = {});

        void updateCards(
            const vector<Hand>& hands,
            const vector<uint8_t>& community_cards
        );

        void reset();

        void setAliveHands(const vector<Hand>& hands);
        void setHand(int player_idx, const Hand& hand);
        void setFlop(const array<uint8_t, 3>& flop, bool keep_next_stages = true);
        void setTurn(uint8_t turn, bool keep_next_stages = true);
        void setRiver(uint8_t river);

        bool isHandSet(int player_idx) const;
        bool areHandsSet() const;
        
        bool isFlopSet() const;
        bool isTurnSet() const;
        bool isRiverSet() const;

        bool isStageSet(Stage stage) const;
        bool cardsSetUpToStage(Stage stage, int player_idx) const;

        vector<uint8_t> getCards(Stage stage, int player_idx) const;
        const Hand& getPlayerHand(int player_idx) const;
        
        vector<uint8_t> getCommunityCards(Stage stage) const;
        const vector<uint8_t>& getCommunityCards() const;

        vector<uint8_t> getFlop() const;
        uint8_t getTurn() const;
        uint8_t getRiver() const;

        int getNumberOfPlayers() const;

        const vector<int>& getDeadPlayers() const;
        const vector<int>& getAlivePlayers() const;
        bool isPlayerDead(int player_idx) const;
        bool isPlayerAlive(int player_idx) const;
        const vector<bool>& getPlayerAliveMask() const;

        const vector<uint8_t>& getStageIndepCanonicalCards(Stage stage, int player_idx) const;
        const vector<uint8_t>& getStageDepCanonicalCards(Stage stage, int player_idx) const;

        static constexpr uint64_t NOT_SET_ID = PlayerRoundCards::NOT_SET_ID;

        uint64_t getStateIndepId(Stage stage, int player_idx) const;
        uint64_t getStateDepId(Stage stage, int player_idx) const;

    private:
        AlivePlayersIdx alive_idx_;
        vector<PlayerRoundCards> per_alive_;
        vector<uint8_t> community_cards_;

        void assertNoDuplicateCards() const;

        /** Valid table index and alive; else throws `invalid_argument`. */
        void throwOnBadPlayer(int player_idx) const;
};
