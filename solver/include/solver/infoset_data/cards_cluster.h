#pragma once

#include "hand_data/stage.h"
#include <array>
#include <cstdint>
#include <filesystem>
#include <unordered_map>
#include <vector>

using namespace std;

// Custom hash for std::array<uint8_t, N> (copyable, noexcept) for use with unordered_map.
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

class ICardsCluster {
public:
    static Stage getStageFromNumberOfCards(int n_cards);    

    virtual int getNClusters(Stage stage) const = 0;
    virtual int getCluster(const vector<uint8_t>& canonical_cards) const;
    virtual int getCluster(const vector<uint8_t>& canonical_cards, Stage stage) const = 0;

    virtual vector<int> getObservedStagesClusters(
        const vector<uint8_t>& canonical_cards,
        Stage last_stage
    ) const;

    virtual vector<int> getObservedStagesClusters(
        const vector<uint8_t>& canonical_cards
    ) const;

    virtual ~ICardsCluster() = default;
};
    

class CardsClusterMap : public ICardsCluster {
public:
    template <size_t n_cards>
    static CardsToIntMap<n_cards> readClusterMap(const filesystem::path& file_name);

    template <size_t n_cards>
    static CardsToIntMap<n_cards> readClusterMap(istream& file);

    CardsClusterMap(
        const CardsToIntMap<5>& flop_cluster_map,
        const CardsToIntMap<6>& turn_cluster_map,
        const CardsToIntMap<7>& river_cluster_map,
        int n_flop_clusters = -1,
        int n_turn_clusters = -1,
        int n_river_clusters = -1
    );
    ~CardsClusterMap() = default;

    int getNClusters(Stage stage) const override;
    int getCluster(const vector<uint8_t>& canonical_cards, Stage stage) const override;

private:
    int getPreflopCluster(const vector<uint8_t>& canonical_cards) const;
    int getFlopCluster(const vector<uint8_t>& canonical_cards) const;
    int getTurnCluster(const vector<uint8_t>& canonical_cards) const;
    int getRiverCluster(const vector<uint8_t>& canonical_cards) const;

    CardsToIntMap<5> flop_cluster_map_;
    CardsToIntMap<6> turn_cluster_map_;
    CardsToIntMap<7> river_cluster_map_;

    int n_preflop_clusters_;
    int n_flop_clusters_;
    int n_turn_clusters_;
    int n_river_clusters_;
};


#include "solver/infoset_data/cards_cluster.hpp"