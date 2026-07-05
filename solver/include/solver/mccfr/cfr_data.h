#pragma once

#include "abstract/regret_data/regret_data.h"
#include "gtl/phmap.hpp"
#include <cstddef>
#include <vector>

using namespace std;

// Metadata about an strategy key (separate from regret data for utility compatibility)
struct StrategyKeyMeta {
    vector<int> available_actions;
    size_t visit_count = 0;

    explicit StrategyKeyMeta(const vector<int>& available_actions)
        : available_actions(available_actions)
    {}
};

// immutable container for execution after the training
struct CumulativeStrategyData {
    const vector<double> cumulative_strategy_;
};


template <typename SK>
using StrategyMetaMap = gtl::flat_hash_map<SK, StrategyKeyMeta>;

template <typename SK>
using StrategyRegretMap = gtl::flat_hash_map<SK, RegretData>;

template <typename SK>
using CumulativeStrategyMap = gtl::flat_hash_map<SK, CumulativeStrategyData>;

template <typename SK>
struct CFRData {
    StrategyRegretMap<SK> regret_data_;
    StrategyMetaMap<SK> infoset_meta_;
};
