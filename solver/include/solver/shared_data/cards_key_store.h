#pragma once

#include "solver/infoset_data/cards_key.h"
#include "solver/infoset_data/cluster_cards_key.h"
#include "solver/round_cards.h"
#include "hand_data/stage.h"
#include <unordered_map>

using namespace std;


template <CardsKey CK>
class CardsKeyStore {
public:
    CardsKeyStore();
    ~CardsKeyStore() = default;

    const CK& getCardsKey(Stage stage, int player_idx) const;
    void updateCards(const RoundCards& round_cards);

private:
    using PlayerCardsKeyMap = unordered_map<int, CK>;
    unordered_map<Stage, PlayerCardsKeyMap> stage_to_player_cards_key_map_;
};


template <CardsKey CK>
const CK& CardsKeyStore<CK>::getCardsKey(Stage stage, int player_idx) const {
    return stage_to_player_cards_key_map_.at(stage).at(player_idx);
}

template <CardsKey CK>
void CardsKeyStore<CK>::updateCards(
    const RoundCards& round_cards
) {
    for (Stage stage = Stage::PREFLOP; stage <= Stage::RIVER; stage = Stage(stage + 1)) {
        for (int player_idx = 0; player_idx < round_cards.getNumberOfPlayers(); player_idx++) {
            const vector<uint8_t>& canonical_cards = round_cards.getCanonicalFormCards(stage, player_idx);
            stage_to_player_cards_key_map_[stage][player_idx] = CK(canonical_cards);
        }
    }
}

using ClusterCardsKeyStore = CardsKeyStore<ClusterCardsKey>;