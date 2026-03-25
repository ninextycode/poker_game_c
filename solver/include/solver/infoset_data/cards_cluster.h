#pragma once

#include "hand_data/hand.h"
#include "hand_data/stage.h"
#include <array>
#include <cstdint>
#include <filesystem>
#include <iosfwd>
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

/** Map: array of K cards (uint8_t) -> cluster index (int). */
template <size_t K>
using CardsToIntMap = unordered_map<array<uint8_t, K>, int, ArrayHash<K>>;

class CardsClusterMap {
public:
    template <size_t n_cards>
    static CardsToIntMap<n_cards> readStageCardsMap(const filesystem::path& file_name);

    /** Same format as readStageCardsMap(path), but reads file ranges in parallel (one ifstream per thread). */
    template <size_t n_cards>
    static CardsToIntMap<n_cards> readStageCardsMapMP(const filesystem::path& file_name);

    template <size_t n_cards>
    static CardsToIntMap<n_cards> readStageCardsMap(istream& file);

    static CardsClusterMap readCardsClusterMap(const filesystem::path& folder);

    CardsClusterMap(
        CardsToIntMap<5> flop_cluster_map,
        CardsToIntMap<6> turn_cluster_map,
        CardsToIntMap<7> river_cluster_map,
        int n_flop_clusters = -1,
        int n_turn_clusters = -1,
        int n_river_clusters = -1
    );
    ~CardsClusterMap() = default;

    static Stage getStageFromNumberOfCards(int n_cards);

    int getNClusters(Stage stage) const;

    int getCluster(const vector<uint8_t>& canonical_cards) const;
    int getCluster(const vector<uint8_t>& canonical_cards, Stage stage) const;

    int getPreflopCluster(const Hand& hand) const;
    int getFlopCluster(const array<uint8_t, 5>& cards) const;
    int getTurnCluster(const array<uint8_t, 6>& cards) const;
    int getRiverCluster(const array<uint8_t, 7>& cards) const;

    int getPreflopCluster(const vector<uint8_t>& cards) const;
    int getFlopCluster(const vector<uint8_t>& cards) const;
    int getTurnCluster(const vector<uint8_t>& cards) const;
    int getRiverCluster(const vector<uint8_t>& cards) const;

private:
    /**
     * Seeks to byte offset `range_start * entry_size` and reads entry indices in [range_start, range_end).
     * Each entry is n_cards bytes + 4-byte cluster id. Requires a seekable stream (e.g. ifstream).
     */
    template <size_t n_cards>
    static CardsToIntMap<n_cards> readStageCardsMapSegment(
        istream& file,
        size_t entry_size,
        size_t range_start,
        size_t range_end
    );

    CardsToIntMap<5> flop_cluster_map_;
    CardsToIntMap<6> turn_cluster_map_;
    CardsToIntMap<7> river_cluster_map_;

    int n_preflop_clusters_;
    int n_flop_clusters_;
    int n_turn_clusters_;
    int n_river_clusters_;
};

#include "solver/infoset_data/cards_cluster.hpp"
