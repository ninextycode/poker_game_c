#include "abstract/regret_data/regret_data.h"
#include "round_view/round_infoset.h"
#include "solver/infoset_data/infoset_key.h"
#include <vector>
#include <cstddef>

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



using InfoSetMetaMap = unordered_map<InfoSetKey, InfoSetMeta>;
using RegretDataMap = unordered_map<InfoSetKey, RegretData>;

struct CFRData {
    RegretDataMap regret_data_;
    InfoSetMetaMap infoset_meta_;
};
