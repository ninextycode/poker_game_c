#pragma once

#include "gtl/phmap.hpp"
#include "hand_data/stage.h"
#include "solver/round_cards/cards_data_interface.h"
#include "solver/round_cards/hand_range.h"
#include "solver/straregy_key/cards_cluster_key.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <iosfwd>
#include <limits>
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
        shared_ptr<const ICardsClusterKeyMap> cluster_key_map
    );

    // Cards' keys are not unique, different cards can collide to the same key
    // during registry built, we need to choose whether to add a key
    // or whether it already exists
    uint32_t getOrAddCardsKeyId(const CardsClusterKey& key);

    uint32_t getCardsKeyId(const CardsClusterKey& key) const;

    const CardsClusterKey& getCardsClusterKey(uint32_t id) const;

    size_t size() const;

    // Format, written to / read from a shared stream
    // size
    // All cards keys in the order of their ids, 16 bytes each
    //   CardsKey0 (id 0)
    //   CardsKey1 (id 1)
    //   ...
    //   CardsKeyN
    void serializeInto(ostream& out) const;
    static CardsKeyRegistrySingle deserializeFrom(istream& in);

    bool operator==(const CardsKeyRegistrySingle& other) const {
        // the map is derived from cards_keys_, comparing the id-ordered vector is enough
        return cards_keys_ == other.cards_keys_;
    }

private:
    gtl::flat_hash_map<CardsClusterKey, uint32_t> cards_key_ids_;
    vector<CardsClusterKey> cards_keys_;
};

using CardsKeyRegistryStages = array<CardsKeyRegistrySingle, N_BETTING_STAGES>;

// Cards key ids of one hand on one board, indexed by stage.
// Stages outside the requested range hold CardsKeyRegistry::INVALID_ID.
using CardsKeyIdsByStages = array<uint32_t, N_BETTING_STAGES>;


class CardsKeyRegistry {
/*
    The class maps cards cluster keys to cards key ids
    mapping applies for all players and all stages,
    but ids are distinct only within each player-stage group

    The registry owns the cluster key map it was built with:
    ids are only meaningful for keys produced by that map,
    cards -> key -> id is resolved in one place - here
*/
public:
    inline static constexpr uint32_t INVALID_ID = numeric_limits<uint32_t>::max();

    CardsKeyRegistry() = default;

    static CardsKeyRegistry buildRegistry(
        const vector<optional<HandRange>>& hand_ranges,
        shared_ptr<const ICardsClusterKeyMap> cluster_key_map,
        span<const uint8_t> fixed_community_cards
    );

    const ICardsClusterKeyMap& clusterKeyMap() const { return *cluster_key_map_; }

    // throw on an unknown key or a player without a registry
    uint32_t getCardsKeyId(
        Stage stage,
        int player,
        const CardsClusterKey& key
    ) const;

    // cards -> key (via the owned cluster key map) -> id for every stage
    // in [first_stage, last_stage]; the key itself never leaves this call
    CardsKeyIdsByStages getCardsKeyIds(
        const Hand& hand,
        span<const uint8_t> community_cards,
        int player,
        Stage first_stage = Stage::PREFLOP,
        Stage last_stage = Stage::RIVER
    ) const;

    const CardsClusterKey& getCardsClusterKey(
        Stage stage,
        int player,
        uint32_t id
    ) const;

    // number of distinct cards keys registered for the player at the stage
    size_t size(Stage stage, int player) const;

    size_t numPlayers() const { return registries_.size(); }
    bool hasPlayer(int player) const {
        return player >= 0
            && size_t(player) < registries_.size()
            && registries_[player].has_value();
    }

    // Format
    // magic (8 bytes, the last one is the format version)
    // number of players
    // Per player
    //   has_registry flag
    //   if has, then for a player, per stage
    //     CardsKeyRegistrySingle payload (an unplayable stage simply has zero keys)
    // The cluster key map is not part of the payload
    // The file holds exactly one registry, trailing bytes are rejected
    void serialize(const filesystem::path& path) const;
    static CardsKeyRegistry deserialize(
        const filesystem::path& path,
        shared_ptr<const ICardsClusterKeyMap> cluster_key_map
    );

    // same keys in the same id order for every player and stage,
    // the cluster key map identity is not compared
    bool operator==(const CardsKeyRegistry& other) const {
        return registries_ == other.registries_;
    }

private:
    CardsKeyRegistry(
        vector<optional<CardsKeyRegistryStages>>&& registries,
        shared_ptr<const ICardsClusterKeyMap> cluster_key_map
    );

    const CardsKeyRegistryStages& stageRegsForPlayer(int player) const;

    vector<optional<CardsKeyRegistryStages>> registries_;
    shared_ptr<const ICardsClusterKeyMap> cluster_key_map_;
};
