#pragma once

#include "solver/crf_data.h"
#include "solver/hollow_round_node.h"
#include "solver/round_node.h"
#include "solver/infoset_data/cluster_cards_key.h"
#include "solver/shared_data/cards_key_store.h"
#include "solver/shared_data/player_equity_store.h"
#include <cstdint>
#include <functional>
#include <chrono>
#include <memory>

using namespace std;


class HollowMCCFR {
public:
    using ISKey = InfoSetKey<ClusterCardsKey, HashActionKey>;

    HollowMCCFR(
        shared_ptr<HollowRoundNode> root_node,
        shared_ptr<CFRData<ISKey>> cfr_regred_data
    );

    void run();

private:
    shared_ptr<HollowRoundNode> root_node_;
    shared_ptr<CFRData<ISKey>> cfr_regred_data_;

    void runForPlayer(int player_idx);
};