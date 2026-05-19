#pragma once

#include "solver/straregy_key/cards_cluster_key.h"
#include "solver/straregy_key/cards_cluster_map.h"
#include "solver/round_cards/round_cards.h"
#include "solver/shared_data/cards_key_store.h"
#include "hand_data/stage.h"

#include <memory>

using namespace std;

class ClusterCardsKeyFactory : public ICardsKeyFactory<CardsClusterKey> {
public:
    explicit ClusterCardsKeyFactory(shared_ptr<const CardsClusterMap> cards_cluster_mapper);

    CardsClusterKey createCardsKey(
        const RoundCards& round_cards,
        Stage stage,
        int player_idx
    ) const override;

private:
    shared_ptr<const CardsClusterMap> cards_cluster_mapper_;
};
