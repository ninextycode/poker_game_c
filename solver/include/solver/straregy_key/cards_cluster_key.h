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

    size_t size() const { return n_clusters_; }
    span<const uint32_t> getClustersOnObservedStages() const {
        return span(clusters_.data(), n_clusters_);
    }

    size_t getHash() const;
    bool operator==(const CardsClusterKey& other) const;

    vector<byte> serialize() const;
    static CardsClusterKey deserialize(const vector<byte>& bytes);

private:
    array<uint32_t, N_BETTING_STAGES> clusters_{};
    uint8_t n_clusters_ = 0;
};

static_assert(CardsKey<CardsClusterKey>, "CardsClusterKey must be a CardsKey");
