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
#include <unordered_map>
#include <vector>

using namespace std;

// Custom hash for std::array<uint8_t, N> (copyable, noexcept) for use in unordered_map.
template <size_t N>
struct ArrayHash {
    static size_t hashUnder8Bytes(const array<uint8_t, N>& a) noexcept {
        uint64_t v = 0;
        for (size_t i = 0; i < N; ++i)
            v |= static_cast<uint64_t>(a[i]) << (i * 8);
        return static_cast<size_t>(v);
    }

    static size_t hashOver8Bytes(const array<uint8_t, N>& a) noexcept {
        size_t h = 0;
        for (size_t i = 0; i < N; ++i)
            h = h * 31u + static_cast<size_t>(a[i]);
        return h;
    }

    size_t operator()(const array<uint8_t, N>& a) const noexcept {
        if constexpr (N <= 8) {
            return hashUnder8Bytes(a);
        } else {
            return hashOver8Bytes(a);
        }
    }
};

/** Map: packed card key (see cardsToKey) -> cluster index. Serialized with gtl::BinaryOutputArchive / load via BinaryInputArchive. */
// Key is a byte concatenation of canonical card bytes, base-256, NOT the canonical id
using CardsToIntMap = gtl::flat_hash_map<uint64_t, uint32_t>;

/** Previous map: array of K cards (uint8_t) -> cluster id (uint32_t). */
template <size_t K>
using CardsToIntMap_old = unordered_map<array<uint8_t, K>, uint32_t, ArrayHash<K>>;

class CardsClusterMap {
public:
    static uint64_t cardsToKey(const uint8_t* cards, int n_cards) noexcept;
    static uint64_t cardsToKey(const uint8_t* cards, Stage stage) noexcept;

    static CardsToIntMap readStageCardsMap(const filesystem::path& file_name);

    /** For phmap dumps this delegates to readStageCardsMap (single load). */
    static CardsToIntMap readStageCardsMapMP(const filesystem::path& file_name);

    template <size_t n_cards>
    static CardsToIntMap_old<n_cards> readStageCardsMap_old(const filesystem::path& file_name);

    /** Same format as readStageCardsMap_old(path), but reads file ranges in parallel (one ifstream per thread). */
    template <size_t n_cards>
    static CardsToIntMap_old<n_cards> readStageCardsMapMP_old(const filesystem::path& file_name);

    template <size_t n_cards>
    static CardsToIntMap_old<n_cards> readStageCardsMap_old(istream& file);

    static CardsClusterMap readCardsClusterMap(const filesystem::path& folder);

    CardsClusterMap(
        CardsToIntMap flop_cluster_map,
        CardsToIntMap turn_cluster_map,
        CardsToIntMap river_cluster_map,
        optional<uint32_t> n_flop_clusters = nullopt,
        optional<uint32_t> n_turn_clusters = nullopt,
        optional<uint32_t> n_river_clusters = nullopt
    );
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
    /**
     * Seeks to byte offset `range_start * entry_size` and reads entry indices in [range_start, range_end).
     * Each entry is n_cards bytes + 4-byte cluster id. Requires a seekable stream (e.g. ifstream).
     */
    template <size_t n_cards>
    static CardsToIntMap_old<n_cards> readStageCardsMapSegment_old(
        istream& file,
        size_t entry_size,
        size_t range_start,
        size_t range_end
    );

    CardsToIntMap flop_cluster_map_;
    CardsToIntMap turn_cluster_map_;
    CardsToIntMap river_cluster_map_;

    uint32_t n_preflop_clusters_;
    uint32_t n_flop_clusters_;
    uint32_t n_turn_clusters_;
    uint32_t n_river_clusters_;
};

#include "solver/straregy_key/cards_cluster.hpp"
