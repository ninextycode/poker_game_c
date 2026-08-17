#pragma once

#include "solver/straregy_key/action_history_key.h"
#include "solver/straregy_key/strategy_key.h"
#include "solver/straregy_key/cards_cluster_key.h"
#include "abstract/regret_data/regret_data.h"
#include "gtl/phmap.hpp"

using namespace std;

namespace hollow_mccfr {

    using SKey = StrategyKey<CardsClusterKey, ActionHistoryKey>;
    using ActionBucketFlatMap = gtl::flat_hash_map<CardsClusterKey, RegretData>;
}