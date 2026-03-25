#include "solver/infoset_data/cluster_cards_key_factory.h"

#include <stdexcept>

ClusterCardsKeyFactory::ClusterCardsKeyFactory(shared_ptr<const CardsClusterMap> cards_cluster_mapper)
    : cards_cluster_mapper_(std::move(cards_cluster_mapper)) {}

ClusterCardsKey ClusterCardsKeyFactory::createCardsKey(
    const RoundCards& round_cards,
    Stage stage,
    int player_idx
) const {
    if (!cards_cluster_mapper_) {
        throw invalid_argument("ClusterCardsKeyFactory: null cards cluster mapper");
    }

    const CardsClusterMap& m = *cards_cluster_mapper_;
    vector<int> clusters;
    clusters.reserve(4);

    if (stage >= Stage::PREFLOP) {
        auto preflop = round_cards.getCanonicalHandPreflop(player_idx);
        clusters.push_back(m.getPreflopCluster(preflop));
    }
    if (stage >= Stage::FLOP) {
        auto flop = round_cards.getStageIndependentCanonicalFlop(player_idx);
        clusters.push_back(m.getFlopCluster(flop));
    }
    if (stage >= Stage::TURN) {
        auto turn = round_cards.getStageIndependentCanonicalTurn(player_idx);
        clusters.push_back(m.getTurnCluster(turn));
    }
    if (stage >= Stage::RIVER) {
        auto river = round_cards.getStageIndependentCanonicalRiver(player_idx);
        clusters.push_back(m.getRiverCluster(river));
    }

    return ClusterCardsKey(std::move(clusters));
}
