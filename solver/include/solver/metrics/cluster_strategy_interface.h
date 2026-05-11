#pragma once

#include "solver/metrics/strategy_interface.h"
#include "solver/straregy_key/cards_cluster_map.h"
#include "solver/straregy_key/cluster_cards_key.h"
#include "solver/straregy_key/hash_action_key.h"
#include "solver/straregy_key/strategy_key.h"
#include "solver/mccfr/cfr_data.h"

class ClusterStrategyInterface : public StrategyInterface {
public:
    using SKey = StrategyKey<ClusterCardsKey, HashActionKey>;

    ClusterStrategyInterface(
        StrategyRegretMap<SKey>&& strategy_map,
        shared_ptr<CardsClusterMap> cards_cluster_map
    );

    ~ClusterStrategyInterface() override = default;

    optional<vector<double>> getStrategy(
        Stage stage,
        int player_index,
        const Hand& hand,
        const vector<uint8_t>& community_cards,
        const RoundActions& action_history
    ) override;

private:
    StrategyRegretMap<SKey> strategy_map_;
    shared_ptr<CardsClusterMap> cards_cluster_map_;
};
