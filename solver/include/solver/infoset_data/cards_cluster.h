#pragma once

#include "hand_data/stage.h"
#include <array>
#include <filesystem>
#include <vector>
#include <unordered_map>
#include <cstdint>

using namespace std;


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
    static unordered_map<array<uint8_t, n_cards>, int> readClusterMap(
        const filesystem::path& file_name
    );
    
    template <size_t n_cards>
    static unordered_map<array<uint8_t, n_cards>, int> readClusterMap(istream& file);

    CardsClusterMap(
        const unordered_map<array<uint8_t, 5>, int>& flop_cluster_map,
        const unordered_map<array<uint8_t, 6>, int>& turn_cluster_map,
        const unordered_map<array<uint8_t, 7>, int>& river_cluster_map,
        int n_flop_clusters = -1,
        int n_turn_clusters = -1,
        int n_river_clusters = -1
    );
    ~CardsClusterMap() = default;

    int getNClusters(Stage stage) const override;
    int getCluster(const vector<uint8_t>& canonical_cards) const override;
    int getCluster(const vector<uint8_t>& canonical_cards, Stage stage) const override;

private:
    int getPreflopCluster(const vector<uint8_t>& canonical_cards) const;
    int getFlopCluster(const vector<uint8_t>& canonical_cards) const;
    int getTurnCluster(const vector<uint8_t>& canonical_cards) const;
    int getRiverCluster(const vector<uint8_t>& canonical_cards) const;

    unordered_map<array<uint8_t, 5>, int> flop_cluster_map_;
    unordered_map<array<uint8_t, 6>, int> turn_cluster_map_;
    unordered_map<array<uint8_t, 7>, int> river_cluster_map_;

    int n_preflop_clusters_;
    int n_flop_clusters_;
    int n_turn_clusters_;
    int n_river_clusters_;
};


#include "solver/infoset_data/cards_cluster.hpp"