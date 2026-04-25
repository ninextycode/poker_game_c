#pragma once

#include "abstract/regret_data/regret_data.h"
#include "round_view/round_infoset.h"
#include <cstddef>
#include <unordered_map>
#include <vector>

using namespace std;

// Metadata about an infoset (separate from regret data for utility compatibility)
struct InfoSetMeta {
    RoundInfoSet info_set;
    vector<int> available_actions;
    size_t visit_count = 0;

    InfoSetMeta(
        const RoundInfoSet& info_set,
        const vector<int>& available_actions
    ) :
        info_set(info_set),
        available_actions(available_actions)
    {}
};


template <typename SK>
using InfoSetMetaMap = unordered_map<SK, InfoSetMeta>;

template <typename SK>
using InfoSetRegretMap = unordered_map<SK, RegretData>;

template <typename SK>
struct CFRData {
    InfoSetRegretMap<SK> regret_data_;
    InfoSetMetaMap<SK> infoset_meta_;
};


template <typename SK>
struct CFRDataFast {
    vector<SK> infoset_keys_;
    vector<RegretData> regret_data_by_key_;
    vector<InfoSetMeta> infoset_meta_by_key_;
};