#pragma once

#include "gtl/phmap.hpp"
#include "hand_data/stage.h"
#include "solver/round_cards/cards_data_interface.h"
#include "solver/round_cards/hand_range.h"
#include "solver/straregy_key/cards_cluster_key.h"

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

using namespace std;

class CardsKeyRegistrySingle {
/*
    The class maps cards cluster keys to cards key ids
    Note that mapping applies only for a fixed player and a fixed stage
*/
public:
    static CardsKeyRegistrySingle buildRegistry(
        const HandRange& hand_range,
        Stage stage,
        span<const uint8_t> fixed_community_cards,
        shared_ptr<ICardsClusterKeyMap> cluster_key_map
    );

    // Cards' keys are not unique, different cards can collide to the same key
    // during registry built, we need to choose whether to add a key
    // or whether it already exists
    uint32_t getOrAddCardsKeyId(const CardsClusterKey& key);

    uint32_t getCardsKeyId(const CardsClusterKey& key) const;

    const CardsClusterKey& getCardsClusterKey(uint32_t id) const;

    size_t size() const;
private:
    gtl::flat_hash_map<CardsClusterKey, uint32_t> cards_key_ids_;
    vector<CardsClusterKey> cards_keys_;
};

using CardsKeyRegistryStages = array<CardsKeyRegistrySingle, N_BETTING_STAGES>;


class CardsKeyRegistry {
/*
    The class maps cards cluster keys to cards key ids
    mapping applies for all players and all stages,
    but ids are distinct only within each player-stage group
*/
public:
    CardsKeyRegistry() = default;

    static CardsKeyRegistry buildRegistry(
        const vector<optional<HandRange>>& hand_ranges,
        shared_ptr<ICardsClusterKeyMap> cluster_key_map,
        span<const uint8_t> fixed_community_cards
    );

    uint32_t getCardsKeyId(
        Stage stage,
        int player,
        const CardsClusterKey& key
    ) const;

private:
    explicit CardsKeyRegistry(vector<optional<CardsKeyRegistryStages>>&& registries);

    vector<optional<CardsKeyRegistryStages>> registries_;
};
