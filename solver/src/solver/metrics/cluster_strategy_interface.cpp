#include "solver/metrics/cluster_strategy_interface.h"

#include "hand_data/card.h"
#include "solver/round_cards/player_round_cards.h"

ClusterStrategyInterface::ClusterStrategyInterface(
    StrategyRegretMap<SKey>&& strategy_map,
    shared_ptr<CardsClusterMap> cards_cluster_map
) :
    strategy_map_(std::move(strategy_map)),
    cards_cluster_map_(std::move(cards_cluster_map))
{}

optional<vector<double>> ClusterStrategyInterface::getStrategy(
    Stage stage,
    int /*player_index*/,
    const Hand& hand,
    const vector<uint8_t>& community_cards,
    const RoundActions& action_history
) {
    vector<uint8_t> board5(5, Card::NOT_SET);
    for (size_t i = 0; i < community_cards.size() && i < 5; ++i) {
        board5[i] = community_cards[i];
    }

    PlayerRoundCards prc;
    prc.updateCards(hand, board5);

    vector<uint32_t> clusters_on_observed_stages;
    for (Stage s = Stage::PREFLOP; s <= stage; s = Stage(static_cast<int>(s) + 1)) {
        const vector<uint8_t>& si_canon = prc.getStageIndepCanonicalCards(s);
        clusters_on_observed_stages.push_back(cards_cluster_map_->getCluster(si_canon, s));
    }

    const ClusterCardsKey ckey = ClusterCardsKey(clusters_on_observed_stages);
    const HashActionKey akey = HashActionKey::fromRoundActions(action_history);
    const SKey skey = SKey(ckey, akey);

    const auto it = strategy_map_.find(skey);
    if (it == strategy_map_.end()) {
        return nullopt;
    }
    return it->second.getCumulativeStrategy();
}
