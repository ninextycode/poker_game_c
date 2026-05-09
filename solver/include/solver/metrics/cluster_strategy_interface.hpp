#include "solver/metrics/cluster_strategy_interface.h"

template <CardsInterfaceConcept CI>
ClusterStrategyInterface<CI>::ClusterStrategyInterface(
    StrategyRegretMap<SKey>&& strategy_map,
    shared_ptr<CardsClusterMap> cards_cluster_map
) :
    strategy_map_(std::move(strategy_map)),
    cards_cluster_map_(std::move(cards_cluster_map))
{
}

template <CardsInterfaceConcept CI>
StrategyEntry ClusterStrategyInterface<CI>::getStrategy(
    Stage stage,
    const RoundActions& action_history,
    const CI& cards_interface
) {
    vector<uint32_t> clusters_on_observed_stages;
    for (Stage s = Stage::PREFLOP; s <= stage; s = Stage(s + 1)) {
        const vector<uint8_t>& si_canon = cards_interface.getStageIndepCanonicalCards(s);
        clusters_on_observed_stages.push_back(cards_cluster_map_->getCluster(si_canon, s));
    }
    ClusterCardsKey ckey = ClusterCardsKey(clusters_on_observed_stages);
    HashActionKey akey = HashActionKey::fromRoundActions(action_history);
    SKey skey = SKey(ckey, akey);

    auto it = strategy_map_.find(skey);

    if (it == strategy_map_.end()) {
        return StrategyInterface<CI>::empty_strategy_entry_;
    }
    RegretData& regret_data = it->second;

    return StrategyEntry{regret_data.getCumulativeStrategy(), true};
}
