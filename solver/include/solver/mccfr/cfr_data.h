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


template <typename IS>
using InfoSetMetaMap = unordered_map<IS, InfoSetMeta>;

template <typename IS>
using InfoSetRegretMap = unordered_map<IS, RegretData>;

template <typename IS>
struct CFRData {
    InfoSetRegretMap<IS> regret_data_;
    InfoSetMetaMap<IS> infoset_meta_;
};


template <typename IS>
struct CFRDataFast {
    vector<IS> infoset_keys_;
    vector<RegretData> regret_data_by_key_;
    vector<InfoSetMeta> infoset_meta_by_key_;
};