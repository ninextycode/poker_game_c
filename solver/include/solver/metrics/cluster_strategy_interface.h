#pragma once

#include "solver/metrics/strategy_interface.h"
#include "solver/metrics/cards_interface.h"
#include "solver/straregy_key/cards_cluster_map.h"
#include "solver/straregy_key/cluster_cards_key.h"
#include "solver/straregy_key/hash_action_key.h"
#include "solver/straregy_key/strategy_key.h"
#include "solver/mccfr/cfr_data.h"



template <CardsInterfaceConcept CI>
class ClusterStrategyInterface : public StrategyInterface<CI> {
public:
    using SKey = StrategyKey<ClusterCardsKey, HashActionKey>;
    ClusterStrategyInterface(
        StrategyRegretMap<SKey>&& strategy_map,
        shared_ptr<CardsClusterMap> cards_cluster_map
    );

    ~ClusterStrategyInterface() = default;
    
    virtual StrategyEntry getStrategy(
        Stage stage,
        const RoundActions& action_history,
        const CI& cards_interface
    ) override;

private:
    StrategyRegretMap<SKey> strategy_map_;
    shared_ptr<CardsClusterMap> cards_cluster_map_;
};

#include "solver/metrics/cluster_strategy_interface.hpp"