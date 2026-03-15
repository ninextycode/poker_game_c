#pragma once

#include "solver/round_node.h"
#include "solver/infoset_data/cluster_cards_key.h"
#include "solver/shared_data/cards_key_store.h"
#include "solver/shared_data/player_equity_store.h"
#include <cstdint>
#include <functional>
#include <chrono>
#include <memory>
#include "solver/hollow_round_node.h"


using ClusterCardsKeyStore = CardsKeyStore<ClusterCardsKey>;


struct TreeBuildProgress {
    uint64_t round_nodes_visited = 0;
    uint64_t terminal_nodes_built = 0;
    uint64_t decision_nodes_built = 0;
    chrono::steady_clock::time_point start_time;
};


class HollowTreeBuilder {
public:
    using ProgressCallback = std::function<void(const TreeBuildProgress&)>;

    HollowTreeBuilder() = default;

    shared_ptr<HollowActionNode> build(
        shared_ptr<const RoundNode> root_node,
        shared_ptr<ClusterCardsKeyStore> cards_key_store,
        shared_ptr<PlayerEquityStore> player_equity_store,
        ProgressCallback progress_callback = nullptr,
        uint64_t progress_callback_freq = 1
    );

    const TreeBuildProgress& getProgress() const { return progress_; }


    static shared_ptr<HollowRoundNode> buildHollowTreeRecursive(
        shared_ptr<const RoundNode> root_node,
        shared_ptr<ClusterCardsKeyStore> cards_key_store,
        shared_ptr<PlayerEquityStore> player_equity_store
    );

    static shared_ptr<HollowRoundNode> buildHollowTreeStack(
        shared_ptr<const RoundNode> root_node,
        shared_ptr<ClusterCardsKeyStore> cards_key_store,
        shared_ptr<PlayerEquityStore> player_equity_store
    );
private:
    shared_ptr<ClusterCardsKeyStore> cards_key_store_;
    shared_ptr<PlayerEquityStore> player_equity_store_;
    ProgressCallback progress_callback_;
    uint64_t progress_callback_freq_;
    TreeBuildProgress progress_;

    void reportProgressIfNeeded();
};


class HollowTreeBuilderMP {
public:
    shared_ptr<HollowActionNode> build(
        shared_ptr<const RoundNode> root_node,
        shared_ptr<ClusterCardsKeyStore> cards_key_store,
        shared_ptr<PlayerEquityStore> player_equity_store,
        size_t frontier_size = 32
    );
};
