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
    vector<uint32_t> clusters;
    clusters.reserve(4);

    if (stage >= Stage::PREFLOP) {
        uint64_t preflop_key = round_cards.getCanonicalHandPreflopKey(player_idx);
        clusters.push_back(m.getPreflopClusterByKey(preflop_key));
    }
    if (stage >= Stage::FLOP) {
        uint64_t flop_key = round_cards.getStageIndepCanonicalFlopKey(player_idx);
        clusters.push_back(m.getFlopClusterByKey(flop_key));
    }
    if (stage >= Stage::TURN) {
        uint64_t turn_key = round_cards.getStageIndepCanonicalTurnKey(player_idx);
        clusters.push_back(m.getTurnClusterByKey(turn_key));
    }
    if (stage >= Stage::RIVER) {
        uint64_t river_key = round_cards.getStageIndepCanonicalRiverKey(player_idx);
        clusters.push_back(m.getRiverClusterByKey(river_key));
    }

    return ClusterCardsKey(std::move(clusters));
}
