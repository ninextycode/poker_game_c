#pragma once

#include "hand_data/stage.h"
#include "solver/straregy_key/cards_key.h"
#include "solver/straregy_key/hash_utils.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <vector>

using namespace std;

class CardsClusterMap;

class CardsClusterKeyBytes {
public:
    CardsClusterKeyBytes() = default;
    explicit CardsClusterKeyBytes(span<const uint32_t> clusters_on_observed_stages);
    explicit CardsClusterKeyBytes(__uint128_t key_bits);

    inline size_t size() const { return key_bits & 0xFFFF; }
    inline Stage stage() const {
        size_t n = size();
        if (n == 0) {
            throw invalid_argument("CardsClusterKeyBytes::stage: empty key");
        }
        return Stage(n - 1);
    }

    uint32_t getCluster(Stage stage) const;

    inline size_t getHash() const noexcept {
        size_t hash = 0;
        // low bits
        hash = HashUtils::hashCombineWithValue<__uint128_t>(
            hash, key_bits & ((__uint128_t{1} << 64) - 1)
        ); 
        // high bits
        hash = HashUtils::hashCombineWithValue<__uint128_t>(hash, key_bits >> 64);
        return hash;
    }

    inline bool operator==(const CardsClusterKeyBytes& other) const noexcept { 
        return key_bits == other.key_bits; 
    }

    vector<byte> serialize() const;
    static CardsClusterKeyBytes deserialize(const vector<byte>& bytes);

    CardsClusterKeyBytes getSubKey(Stage last_stage) const;
private:
    // the youngest 2 bytes for the number of observed clusters (1..N_BETTING_STAGES)
    // the next 2 bytes for the preflop cluster
    // the next 3 groups of 4 bytes for flop, turn, and river clusters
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

static_assert(CardsKey<CardsClusterKeyBytes>, "CardsClusterKeyBytes must be a CardsKey");


// ====================================================================================
// CardsClusterKeyArray implementation
// ====================================================================================


class CardsClusterKeyArray {
public:
    static constexpr size_t max_observed_stages = N_BETTING_STAGES;

    CardsClusterKeyArray() = default;
    explicit CardsClusterKeyArray(span<const uint32_t> clusters_on_observed_stages);
    explicit CardsClusterKeyArray(const CardsClusterKeyBytes& packed_key);

    inline size_t size() const { return n_observed_stages_; }
    inline Stage stage() const {
        size_t n = size();
        if (n == 0) {
            throw invalid_argument("CardsClusterKeyArray::stage: empty key");
        }
        return Stage(n - 1);
    }

    uint32_t getCluster(Stage stage) const;

    span<const uint32_t> getClustersOnObservedStages() const {
        return span<const uint32_t>(clusters_.data(), n_observed_stages_);
    }

    inline size_t getHash() const noexcept {
        return HashUtils::hashCombineWithSpan(
            0, getClustersOnObservedStages()
        );
    }

    inline bool operator==(const CardsClusterKeyArray& other) const noexcept {
        if (n_observed_stages_ != other.n_observed_stages_) {
            return false;
        }
        for (uint8_t i = 0; i < n_observed_stages_; ++i) {
            if (clusters_[i] != other.clusters_[i]) {
                return false;
            }
        }
        return true;
    }

    vector<byte> serialize() const;
    static CardsClusterKeyArray deserialize(const vector<byte>& bytes);

    CardsClusterKeyArray getSubKey(Stage last_stage) const;
    CardsClusterKeyBytes toPacked() const;
private:
    array<uint32_t, max_observed_stages> clusters_{};
    uint8_t n_observed_stages_ = 0;
};

static_assert(CardsKey<CardsClusterKeyArray>, "CardsClusterKeyArray must be a CardsKey");



using CardsClusterKey = CardsClusterKeyBytes;  // bytes are marginally more efficient to hash


namespace std {
template <>
struct hash<CardsClusterKeyBytes> {
    size_t operator()(const CardsClusterKeyBytes& key) const noexcept {
        return key.getHash();
    }
};

template <>
struct hash<CardsClusterKeyArray> {
    size_t operator()(const CardsClusterKeyArray& key) const noexcept {
        return key.getHash();
    }
};
}  // namespace std
