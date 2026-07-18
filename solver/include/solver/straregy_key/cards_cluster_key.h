#pragma once

#include "hand_data/stage.h"
#include "solver/straregy_key/cards_key.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

using namespace std;

class CardsClusterMap;

class CardsClusterKey {
public:
    CardsClusterKey() = default;
    explicit CardsClusterKey(span<const uint32_t> clusters_on_observed_stages);
    explicit CardsClusterKey(__uint128_t key_bits);

    inline size_t size() const { return (key_bits & 0xFFFF) + 1; }
    inline Stage stage() const { return Stage(key_bits & 0xFFFF); }
    
    // span<const uint32_t> getClustersOnObservedStages() const {
    //     return span(clusters_.data(), n_clusters_);
    // }

    inline uint32_t getCluster(Stage stage) const {
        switch (stage) {
            case Stage::PREFLOP:
                return getPreflopCluster();
            case Stage::FLOP:
                return getFlopCluster();
            case Stage::TURN:
                return getTurnCluster();
            case Stage::RIVER:
                return getRiverCluster();
            default:
                throw invalid_argument("CardsClusterKey::getCluster: invalid stage");
        }
    }

    size_t getHash() const;
    bool operator==(const CardsClusterKey& other) const;

    vector<byte> serialize() const;
    static CardsClusterKey deserialize(const vector<byte>& bytes);

    CardsClusterKey getSubKey(Stage last_stage) const;
private:
    // the youngest 2 bytes for the stage
    // the next 2 bytes for the preflop cluster
    // the next 3 groups of 4 bytes for the turn and river clusters
    __uint128_t key_bits = 0;

    inline uint16_t getPreflopCluster() const {
        return (key_bits >> 16) & 0xFFFF;
    }

    inline uint32_t getFlopCluster() const {
        return (key_bits >> 32) & 0xFFFFFFFF;
    }

    inline uint32_t getTurnCluster() const {
        return (key_bits >> 64) & 0xFFFFFFFF;
    }

    inline uint32_t getRiverCluster() const {
        return (key_bits >> 96);
    }
};

static_assert(CardsKey<CardsClusterKey>, "CardsClusterKey must be a CardsKey");

namespace std {
template <>
struct hash<CardsClusterKey> {
    size_t operator()(const CardsClusterKey& key) const noexcept {
        return key.getHash();
    }
};
}  // namespace std
