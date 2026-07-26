#pragma once

#include "hand_data/hand.h"
#include "hand_data/stage.h"
#include <array>
#include <cstdint>
#include <filesystem>
#include <gtl/phmap.hpp>
#include <gtl/phmap_dump.hpp>
#include <iosfwd>
#include <optional>
#include <vector>

using namespace std;

/** Map: packed card key (see cardsToKey) -> cluster index. Serialized with gtl::BinaryOutputArchive / load via BinaryInputArchive. */
// Key is CanonicalFormCards::getCardsFormId (base-52) on canonical card bytes.
using CardsToIntMap = gtl::flat_hash_map<uint64_t, uint32_t>;

class CardsClusterMap {
public:
    static uint64_t cardsToKey(const uint8_t* cards, int n_cards) noexcept;
    static uint64_t cardsToKey(const uint8_t* cards, Stage stage) noexcept;

    static CardsToIntMap readStageCardsMap(const filesystem::path& file_name);

    /** For phmap dumps this delegates to readStageCardsMap (single load). */
    static CardsToIntMap readStageCardsMapMP(const filesystem::path& file_name);

    static CardsClusterMap readCardsClusterMap(const filesystem::path& folder);

    CardsClusterMap(
        CardsToIntMap flop_cluster_map,
        CardsToIntMap turn_cluster_map,
        CardsToIntMap river_cluster_map,
        optional<uint32_t> n_flop_clusters = nullopt,
        optional<uint32_t> n_turn_clusters = nullopt,
        optional<uint32_t> n_river_clusters = nullopt
    );
    CardsClusterMap(const CardsClusterMap&) = default;
    CardsClusterMap(CardsClusterMap&&) noexcept = default;
    ~CardsClusterMap() = default;

    static Stage getStageFromNumberOfCards(int n_cards);

    uint32_t getNClusters(Stage stage) const;

    uint32_t getCluster(const vector<uint8_t>& canonical_cards) const;
    uint32_t getCluster(const vector<uint8_t>& canonical_cards, Stage stage) const;

    uint32_t getPreflopCluster(const Hand& hand) const;
    uint32_t getFlopCluster(const array<uint8_t, 5>& cards) const;
    uint32_t getTurnCluster(const array<uint8_t, 6>& cards) const;
    uint32_t getRiverCluster(const array<uint8_t, 7>& cards) const;

    uint32_t getPreflopCluster(const vector<uint8_t>& cards) const;
    uint32_t getFlopCluster(const vector<uint8_t>& cards) const;
    uint32_t getTurnCluster(const vector<uint8_t>& cards) const;
    uint32_t getRiverCluster(const vector<uint8_t>& cards) const;

    uint32_t getClusterByKey(Stage stage, uint64_t key) const;
    uint32_t getPreflopClusterByKey(uint64_t key) const;
    uint32_t getFlopClusterByKey(uint64_t key) const;
    uint32_t getTurnClusterByKey(uint64_t key) const;
    uint32_t getRiverClusterByKey(uint64_t key) const;
private:
    CardsToIntMap flop_cluster_map_;
    CardsToIntMap turn_cluster_map_;
    CardsToIntMap river_cluster_map_;

    uint32_t n_preflop_clusters_;
    uint32_t n_flop_clusters_;
    uint32_t n_turn_clusters_;
    uint32_t n_river_clusters_;
};
