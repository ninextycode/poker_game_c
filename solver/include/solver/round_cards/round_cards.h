#pragma once

#include "hand_data/hand.h"
#include "hand_data/stage.h"
#include <array>
#include <cstdint>
#include <unordered_map>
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
            const array<uint8_t, 5>& community_cards
        );

        void reset();
        /** One hand per alive player, in `getAlivePlayers()` order (compact; not indexed by table position). */
        void setHands(const vector<Hand>& hands);
        /** Live players only; cards are normalized to ascending order. */
        void setHand(int player_idx, const Hand& hand);
        /**
         * @param keep_next_stages If false, clears turn and river (later board cards) after applying the flop.
         */
        void setFlop(const array<uint8_t, 3>& flop, bool keep_next_stages = true);
        /**
         * @param keep_next_stages If false, clears river after applying the turn.
         */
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
        const array<uint8_t, 5>& getCommunityCards() const;
        array<uint8_t, 3> getFlop() const;
        uint8_t getTurn() const;
        uint8_t getRiver() const;

        const vector<int>& getDeadPlayers() const { return dead_players_; }
        const vector<int>& getAlivePlayers() const { return alive_players_; }
        /** O(1): false if player_idx is out of range or that player is dead. */
        bool isPlayerAlive(int player_idx) const;
        /** Length `n_players_`; player `p` is alive iff `getPlayerAliveMask()[p]`. */
        const vector<bool>& getPlayerAliveMask() const { return is_alive_; }

        const Hand& getCanonicalHandPreflop(int player_idx) const;

        const array<uint8_t, 5>& getStageIndependentCanonicalFlop(int player_idx) const;
        const array<uint8_t, 6>& getStageIndependentCanonicalTurn(int player_idx) const;
        const array<uint8_t, 7>& getStageIndependentCanonicalRiver(int player_idx) const;

        const array<uint8_t, 5>& getStageDependentCanonicalFlop(int player_idx) const;
        const array<uint8_t, 6>& getStageDependentCanonicalTurn(int player_idx) const;
        const array<uint8_t, 7>& getStageDependentCanonicalRiver(int player_idx) const;

        static constexpr uint64_t NOT_SET_KEY = UINT64_MAX;

        uint64_t getCanonicalHandPreflopKey(int player_idx) const;
        uint64_t getStageIndepCanonicalFlopKey(int player_idx) const;
        uint64_t getStageIndepCanonicalTurnKey(int player_idx) const;
        uint64_t getStageIndepCanonicalRiverKey(int player_idx) const;

        uint64_t getStageDepCanonicalFlopKey(int player_idx) const;
        uint64_t getStageDepCanonicalTurnKey(int player_idx) const;
        uint64_t getStageDepCanonicalRiverKey(int player_idx) const;
    
        uint64_t getStateIndepKey(Stage stage, int player_idx) const;
        uint64_t getStateDepKey(Stage stage, int player_idx) const;

        int getNumberOfPlayers() const { return n_players_; }

        bool isPlayerDead(int player_idx) const;

    private:
        template<size_t N>
        static void resetCards(vector<array<uint8_t, N>>& cards, int size) {
            cards.resize(size);
            for (array<uint8_t, N>& c : cards) { c.fill(Card::NOT_SET); }
        }

        int n_players_;
        int n_alive_players_;
        vector<int> dead_players_;
        vector<int> alive_players_;
        /** size n_players_; player index p is alive iff is_alive_[p]. */
        vector<bool> is_alive_;
        array<uint8_t, 5> community_cards_;
        unordered_map<int, int> player_idx_to_data_idx_;
        vector<Hand> player_hands_;

        vector<Hand> canonical_hands_preflop_;
        vector<array<uint8_t, 5>> stage_indep_canonical_flop_;
        vector<array<uint8_t, 6>> stage_indep_canonical_turn_;
        vector<array<uint8_t, 7>> stage_indep_canonical_river_;
        vector<array<uint8_t, 5>> stage_dep_canonical_flop_;
        vector<array<uint8_t, 6>> stage_dep_canonical_turn_;
        vector<array<uint8_t, 7>> stage_dep_canonical_river_;
        vector<uint64_t> canonical_hands_preflop_key_;
        vector<uint64_t> stage_indep_canonical_flop_key_;
        vector<uint64_t> stage_indep_canonical_turn_key_;
        vector<uint64_t> stage_indep_canonical_river_key_;
        vector<uint64_t> stage_dep_canonical_flop_key_;
        vector<uint64_t> stage_dep_canonical_turn_key_;
        vector<uint64_t> stage_dep_canonical_river_key_;

        uint8_t* stageIndependentCanonicalPointer(Stage stage, int player_idx);
        uint8_t* stageDependentCanonicalPointer(Stage stage, int player_idx);

        void resetCanonicalStorage();

        void resetCanonicalForPlayer(int player_idx);
        void resetCanonicalForPlayerFromStage(Stage stage, int player_idx);

        bool recomputeCanonicalPreflopForPlayer(int player_idx);
        bool recomputeCanonicalPostflopForPlayer(Stage stage, int player_idx);

        void recomputeCanonicalFromStage(Stage stage);
        bool recomputeCanonicalForPlayerFromStage(Stage stage, int player_idx);

        void assertNoDuplicateCards() const;

        /** Valid table index and alive; else throws `invalid_argument`. */
        void throwOnBadPlayer(int player_idx) const;

        int d_idx(int player_idx) const { return player_idx_to_data_idx_.at(player_idx); }

        uint64_t& getStateIndepKeyRef(Stage stage, int player_idx);
        uint64_t& getStateDepKeyRef(Stage stage, int player_idx);
};
    