#include "solver/metrics/cluster_strategy_interface.h"

#include "hand_data/card.h"
#include "solver/round_cards/player_round_cards.h"

ClusterStrategyInterface::ClusterStrategyInterface(
    CumulativeStrategyMap<SKey>&& strategy_map,
    shared_ptr<mc::CardsClusterKeyMap> cluster_cards_keys_map
) :
    strategy_map_(std::move(strategy_map)),
    cluster_cards_keys_map_(std::move(cluster_cards_keys_map))
{}

optional<vector<double>> ClusterStrategyInterface::getStrategy(
    Stage /*stage*/,
    int /*player_index*/,
    const Hand& hand,
    const vector<uint8_t>& community_cards,
    const RoundActions& action_history
) {
    const CardsClusterKey ckey = cluster_cards_keys_map_->getClusterCardsKey(
        hand, community_cards
    );
    const ActionHashKey akey = ActionHashKey::fromRoundActions(action_history);
    const SKey skey = SKey(ckey, akey);

    const auto it = strategy_map_.find(skey);
    if (it == strategy_map_.end()) {
        return nullopt;
    }
    return it->second.cumulative_strategy_;
}
