#pragma once

#include "solver/metrics/strategy_interface.h"
#include "solver/mixed_cards_node/range_cards_data.h"
#include "solver/straregy_key/cards_cluster_key.h"
#include "solver/straregy_key/action_history_key.h"
#include "solver/straregy_key/strategy_key.h"
#include "solver/mccfr/cfr_data.h"

using namespace std;
namespace mc = mixed_cards;

class ClusterStrategyInterface : public StrategyInterface {
public:
    using SKey = StrategyKey<CardsClusterKey, ActionHistoryKey>;

    ClusterStrategyInterface(
        CumulativeStrategyMap<SKey>&& strategy_map,
        shared_ptr<mc::CardsClusterKeyMap> cluster_cards_keys_map
    );

    ~ClusterStrategyInterface() override = default;

    optional<vector<double>> getStrategy(
        Stage stage,
        const Hand& hand,
        const vector<uint8_t>& community_cards,
        const RoundActions& action_history
    ) override;

private:
    CumulativeStrategyMap<SKey> strategy_map_;
    shared_ptr<mc::CardsClusterKeyMap> cluster_cards_keys_map_;
};
