#pragma once

#include <vector>
#include "gtl/phmap.hpp"
#include "solver/straregy_key/cards_cluster_key.h"

using namespace std;

class ActionBucket {
public:
    ActionBucket();
    ~ActionBucket();

    span<double> getRegretValues(const CardsClusterKey& cards_key);

    
private:
    vector<double> regret_values_;
    // todo check if the map from 128 bit id is faster
    gtl::flat_hash_map<CardsClusterKey, size_t> key_to_index_map_;
    uint32_t n_action_options_;
};