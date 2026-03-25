#pragma once

#include "solver/infoset_data/cards_key.h"
#include "solver/infoset_data/cluster_cards_key.h"
#include "solver/round_cards.h"
#include "hand_data/stage.h"
#include <concepts>
#include <memory>
#include <unordered_map>
#include <utility>

using namespace std;

template <CardsKey CK>
class ICardsKeyFactory {
public:
    virtual ~ICardsKeyFactory() = default;

    virtual CK createCardsKey(
        const RoundCards& round_cards,
        Stage stage,
        int player_idx
    ) const = 0;
};

template <CardsKey CK>
class CardsKeyStore {
public:
    CardsKeyStore(
        shared_ptr<const ICardsKeyFactory<CK>> factory
    ) : 
        factory_(factory) 
    {}

    const CK& getCardsKey(Stage stage, int player_idx) const {
        return stage_to_player_cards_key_map_.at(stage).at(player_idx);
    }

    void updateCards(const RoundCards& round_cards) {
        for (Stage stage = Stage::PREFLOP; stage <= Stage::RIVER; stage = Stage(stage + 1)) {
            for (int player_idx = 0; player_idx < round_cards.getNumberOfPlayers(); player_idx++) {
                CK key = factory_->createCardsKey(round_cards, stage, player_idx);
                stage_to_player_cards_key_map_[stage].try_emplace(player_idx, key);
            }
        }
    }

private:
    using PlayerCardsKeyMap = unordered_map<int, CK>;
    unordered_map<Stage, PlayerCardsKeyMap> stage_to_player_cards_key_map_;

    shared_ptr<const ICardsKeyFactory<CK>> factory_;
};


using ClusterCardsKeyStore = CardsKeyStore<ClusterCardsKey>;
