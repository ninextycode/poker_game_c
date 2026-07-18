#pragma once

#include "solver/straregy_key/cards_key.h"
#include "solver/straregy_key/cards_cluster_key.h"
#include "solver/round_cards/round_cards.h"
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
    /*
        This class builds and stored the cards key for each player at each stage.
        Cards key is an abstract template that needs to be build by an abstract factory.
        
        TODO: simplify the structure, drop support for non-"cluster" key,
        TODO: this would allow to drop an abstraction layer
    */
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
            const LivePlayersIdx& alive = round_cards.alivePlayersIdx();
            for (int player_idx = 0; player_idx < alive.nPlayers(); player_idx++) {
                if (alive.isDead(player_idx)) {
                    stage_to_player_cards_key_map_[stage].erase(player_idx);
                    continue;
                }
                CK key = factory_->createCardsKey(round_cards, stage, player_idx);
                // Must overwrite each deal: try_emplace only inserts once and would freeze
                // the first sampled cards' CardsClusterKey for all later iterations.
                stage_to_player_cards_key_map_[stage].insert_or_assign(player_idx, std::move(key));
            }
        }
    }

private:
    using PlayerCardsKeyMap = unordered_map<int, CK>;
    unordered_map<Stage, PlayerCardsKeyMap> stage_to_player_cards_key_map_;

    shared_ptr<const ICardsKeyFactory<CK>> factory_;
};


using ClusterCardsKeyStore = CardsKeyStore<CardsClusterKey>;
