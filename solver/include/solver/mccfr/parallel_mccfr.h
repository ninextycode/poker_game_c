#pragma once

#include <array>
#include <cassert>
#include <memory>
#include <optional>
#include <span>
#include <vector>
#include "gtl/phmap.hpp"
#include "hand_data/stage.h"
#include "solver/misc_utils/live_players_idx.h"
#include "solver/round_cards/joint_hand_range.h"
#include "solver/straregy_key/hash_utils.h"
#include "solver/mccfr/bucketed_cfr_data.h"
#include "solver/mccfr/hollow_mccfr.h"
#include "solver/round_cards/cards_data_interface.h"
#include "solver/round_cards/card_sampler.h"
#include "community_cards.h"
#include "solver/round_cards/player_equity_lookup.h"

using namespace std;

namespace hollow_mccfr {

struct ParallelHollowMCCFRWorkerEquityLookupTestAccess;

struct StrategyDelta {
    vector<double> regret_delta;
    vector<double> cumulative_strategy_delta;
    StrategyDelta() = default;

    StrategyDelta(size_t n_actions)
        : regret_delta(n_actions, 0.0),
          cumulative_strategy_delta(n_actions, 0.0) {}

    void resize(size_t n_actions) {
        regret_delta.assign(n_actions, 0.0);
        cumulative_strategy_delta.assign(n_actions, 0.0);
    }
};

struct UpdateRecord {
    // ActionID and CardsClusterKey together form the same information unit as the single StrategyKey
    ActionId action_id = ActionKeyRegistry::INVALID_ID;
    CardsClusterKey cards_key;

    StrategyDelta update;

    UpdateRecord(ActionId action_id_in, CardsClusterKey cards_key_in, StrategyDelta update_in) :
        action_id(action_id_in),
        cards_key(std::move(cards_key_in)),
        update(std::move(update_in))
    {}

    UpdateRecord(ActionId action_id_in, CardsClusterKey cards_key_in, size_t n_actions) :
        action_id(action_id_in),
        cards_key(std::move(cards_key_in)),
        update(n_actions)
    {}
};

struct WorkerRecordPoolStats {
    size_t peak_record_count = 0;
    size_t peak_record_capacity = 0;
    size_t growth_events = 0;
};

class ParallelHollowMCCFRWorker;

class ParallelHollowMCCFR {
public:
    ParallelHollowMCCFR(
        shared_ptr<HollowActionNode> root_node,
        shared_ptr<BucketedCFRData> cfr_data,
        const vector<optional<HandRange>>& ranges,
        vector<uint8_t> fixed_community_cards,
        shared_ptr<ICardsClusterKeyMap> cluster_cards_keys_map,
        shared_ptr<IEquityMap> equity_map,
        // Master seed for worker RNG streams. Reproducible for the same seed
        // and thread count; nullopt seeds from random_device (old behavior).
        optional<uint64_t> master_seed = nullopt
    );

    void run(size_t n_preflop_samples, bool parallel = true);

    void setSamplesPerWorkerPerSync(size_t n) { samples_per_worker_per_sync_ = max(size_t(1), n); }
    size_t samplesPerWorkerPerSync() const { return samples_per_worker_per_sync_; }

    // Zero disables sharded reduction (serial deal-order reduction).
    void setNReductionShards(size_t n) { n_reduction_shards_ = n; }
    size_t nReductionShards() const { return n_reduction_shards_; }

    void setTrackRecordsPerActionId(bool enabled) { track_records_per_action_id_ = enabled; }

    struct Stats {
        size_t records_accumulated = 0;
        size_t strategy_entries_created = 0;
        size_t strategy_entries_updated = 0;

        size_t cycles = 0;
        size_t partial_cycles = 0;
        size_t deals_executed = 0;
        size_t target_traversals_executed = 0;

        double traversal_wall_time_s = 0.0;
        double traversal_busy_time_s = 0.0;
        double reduction_wall_time_s = 0.0;
        double synchronization_wall_time_s = 0.0;

        // Legacy names retained for callers that still read them.
        double traversal_compute_time_s = 0.0;
        double updates_accumulation_time_s = 0.0;

        vector<WorkerRecordPoolStats> worker_record_pool_stats;
        vector<uint64_t> records_per_action_id;
    };

    const Stats& stats() const { return stats_; }

    struct TestAccess;
private:
    ParallelHollowMCCFRWorker makeWorker(
        uint64_t action_rng_seed,
        uint64_t card_sampler_seed
    );

    bool accumulateUpdateRecord(const UpdateRecord& record);

    struct ReduceStatsDelta {
        size_t records_accumulated = 0;
        size_t strategy_entries_created = 0;
        size_t strategy_entries_updated = 0;
    };

    ReduceStatsDelta accumulateUpdateRecordNoStats(const UpdateRecord& record);

    void mergeReduceStats(const ReduceStatsDelta& delta);

    void reduceCycleRecordsDealOrder(
        size_t n_this_cycle,
        size_t n_threads,
        span<const span<const UpdateRecord>> worker_spans
    );

    void reduceCycleRecordsSharded(
        size_t n_this_cycle,
        size_t n_threads,
        span<const span<const UpdateRecord>> worker_spans
    );

    void advanceCycleCounters(size_t n_this_cycle, size_t n_deals_per_cycle);

    void recordCyclePhaseStats(
        double cycle_wall_t0,
        double cycle_trav_wall_s,
        double cycle_red_wall_s
    );

    rng::SplitMix64 seed_maker_;

    shared_ptr<HollowActionNode> root_node_;
    shared_ptr<BucketedCFRData> cfr_data_;
    LivePlayersIdx alive_players_idx_;
    JointHandRange::HandRangeData preflop_hands_;
    vector<uint8_t> fixed_community_cards_;
    shared_ptr<ICardsClusterKeyMap> cluster_cards_keys_map_;
    shared_ptr<IEquityMap> equity_map_;
    vector<ParallelHollowMCCFRWorker> workers_;
    size_t max_total_n_actions_ = 0;
    size_t n_alive_players_ = 0;

    size_t global_training_index_ = 0;
    size_t samples_per_worker_per_sync_ = 1;
    size_t n_reduction_shards_ = 0;
    bool track_records_per_action_id_ = false;
    Stats stats_;
};


class ParallelHollowMCCFRWorker {
    friend class ParallelHollowMCCFR;
    friend struct ParallelHollowMCCFRWorkerEquityLookupTestAccess;
    friend struct ParallelHollowMCCFR::TestAccess;

private:
    ParallelHollowMCCFRWorker(
        const shared_ptr<HollowActionNode>& root_node,
        shared_ptr<const BucketedCFRData> cfr_data,
        const shared_ptr<ICardsClusterKeyMap>& cluster_cards_keys_map,
        const shared_ptr<IEquityMap>& equity_map,
        const LivePlayersIdx& alive_players_idx,
        size_t max_total_n_actions,
        uint64_t action_rng_seed,
        uint64_t card_sampler_seed
    );

    void runAllSeatsOneCardsSample(
        const vector<Hand>& sampled_alive_hands,
        const vector<uint8_t>& fixed_community_cards
    );

    // Per-synchronization scope (§13.2.1): reset the append-only record pool once per
    // barrier cycle. The pool vector keeps its capacity; only logical counts clear.
    void beginSynchronizationBatch();

    // Bookkeeping after each deal inside a batch; does not reset the pool.
    void markDealRecordsComplete();

    span<const UpdateRecord> getUpdateRecords() const {
        return span<const UpdateRecord>(
            update_records_.data(), n_update_records_
        );
    }

    span<const UpdateRecord> dealRecords(size_t batch_deal_index) const;

    void partitionRecordsByShard(size_t n_shards);

    void ensureShardRecordIndicesCapacity(size_t n_shards);

    const vector<vector<uint32_t>>& shardRecordIndices() const {
        return shard_record_indices_;
    }

    WorkerRecordPoolStats recordPoolStats() const;

    struct TraversalFrame {
        enum class Phase : uint8_t {
            TraverseChildren,
            Finalize
        };

        const HollowRoundNode* node = nullptr;
        Phase phase = Phase::TraverseChildren;
        double active_player_reach_probability = 1.0;
        size_t sampled_child_idx = 0;

        ActionId action_id = ActionKeyRegistry::INVALID_ID;
        // we build a catalog of all possible CardsClusterKeys for each player stage
        // the frame's pointer is to point to the cards_keys_by_player_ calalog entry
        const CardsClusterKey* cards_key = nullptr;

        span<double> strategy;
        span<double> child_values;
        size_t n_assigned_child_values = 0;
        double node_value = 0.0;

        // Unchecked downcasts. The traversal flow guarantees the node kind; the
        // asserts catch a mis-routed frame in debug and compile out in release.
        const HollowActionNode* castActionNode() const {
            assert(node && !node->isTerminal());
            return static_cast<const HollowActionNode*>(node);
        }
        const HollowTerminalNodePotEquity* castShowdownNode() const {
            assert(node && node->isShowdown());
            return static_cast<const HollowTerminalNodePotEquity*>(node);
        }
        const HollowTerminalNodeFold* castFoldNode() const {
            assert(node && node->isTerminal() && !node->isShowdown());
            return static_cast<const HollowTerminalNodeFold*>(node);
        }
    };

    // use references to the parent object (it outlives every run)
    const shared_ptr<HollowActionNode>& root_node_;
    const shared_ptr<ICardsClusterKeyMap>& cluster_cards_keys_map_;
    const shared_ptr<IEquityMap>& equity_map_;
    const LivePlayersIdx& alive_players_idx_;

    // copied to keep the const-on-pointee guarantee:
    // a worker must not mutate the shared regret data
    shared_ptr<const BucketedCFRData> cfr_data_;

    rng::SplitMix64 action_rng_;
    SimpleCardSampler card_sampler_;
    vector<double> strategy_buffer_;
    vector<double> child_values_buffer_;
    size_t next_child_data_offset_ = 0;
    vector<TraversalFrame> stack_frames_;
    size_t stack_depth_ = 0;
    // Use flat data vector for update data,
    // each entry is unique and doesnt need to be merged at the level of worker
    // Each key for the node traversed by worker
    // has unique data of player actions up to the node
    // Each update generated by worker is a unique entry with a unique key
    // This is dependent on the use of ActionHistoryKey class
    vector<UpdateRecord> update_records_;
    size_t n_update_records_ = 0;
    vector<size_t> deal_record_ends_;
    vector<vector<uint32_t>> shard_record_indices_;
    WorkerRecordPoolStats pool_stats_;

    #ifndef NDEBUG
    struct DealUpdateKey {
        ActionId action_id;
        CardsClusterKey cards_key;

        bool operator==(const DealUpdateKey& other) const {
            return action_id == other.action_id && cards_key == other.cards_key;
        }
    };
    struct DealUpdateKeyHash {
        size_t operator()(const DealUpdateKey& key) const {
            return HashUtils::hashCombine(
                size_t(key.action_id), key.cards_key.getHash()
            );
        }
    };
    gtl::flat_hash_set<DealUpdateKey, DealUpdateKeyHash> deal_keys_debug_;
    #endif

    int active_player_seat_ = 0;
    CommunityCards community_cards_{5};
    array<optional<HeadsUpPlayerEquityLookup>, N_BETTING_STAGES> player_equity_stage_{};
    Stage first_cards_key_stage_ = Stage::PREFLOP;
    Stage last_cards_key_stage_ = Stage::RIVER;
    // Indexed by alive rank (aIdx); size is fixed at 2
    array<Hand, 2> seat_hands_{};
    array<int, 2> player_seats_{-1, -1};
    array<ICardsClusterKeyMap::KeysByStages, 2> cards_keys_by_player_{};

    TraversalFrame& getStackTopFrame();
    void pushStackFrame(
        const HollowRoundNode* node, double reach_probability
    );
    void popStackFrame();
    void allocateFrameChildData(TraversalFrame& frame, size_t n_actions);
    void releaseFrameChildData(size_t n_actions);

    // Per-deal scope (§13.2.1): hands, board, equity lookups, cards-key catalog, and
    // deal_keys_debug_. Must not touch n_update_records_ or other sync-scoped state.
    void resetWorkerForDeal(
        const vector<Hand>& sampled_alive_hands,
        const vector<uint8_t>& fixed_community_cards
    );
    void runCfrTraversal(int player_idx);
    UpdateRecord& getNextUpdateRecordEntry(
        ActionId action_id, CardsClusterKey cards_key, size_t n_actions
    );
    void trackRecordPoolGrowth(size_t old_capacity, size_t new_capacity);

    const CardsClusterKey& cardsKeyForPlayerStage(int player, Stage stage) const;

    const IPlayerEquityLookup& getPlayerEquityLookupForStage(Stage stage);

    void initializeFrame(
        TraversalFrame& frame,
        const HollowRoundNode* node,
        double reach_probability
    );
    void processFrameNodeNextChild(TraversalFrame& frame);
    void finalizeFrame(TraversalFrame& frame);
    void popFrameAndPropagateValue();

    double getActivePlayerTerminalValue(const TraversalFrame& frame);

    void initializeActivePlayerFrame(TraversalFrame& frame);
    void initializeOpponentFrame(TraversalFrame& frame);
    void initializeFrameKeyAndStrategy(TraversalFrame& frame);

    void finalizeActivePlayerFrame(TraversalFrame& frame);
    void finalizeOpponentFrame(TraversalFrame& frame);

    void pushActivePlayerChildFrame(TraversalFrame& frame, size_t child_idx);
    void pushSampledOpponentChildFrame(TraversalFrame& frame);

    size_t sampleAction(span<const double> strategy);
};

struct ParallelHollowMCCFR::TestAccess {
    static BucketedCFRData& cfrData(ParallelHollowMCCFR& solver) {
        return *solver.cfr_data_;
    }

    static void resetStats(ParallelHollowMCCFR& solver) {
        solver.stats_ = {};
    }

    static void reduceDealOrder(
        ParallelHollowMCCFR& solver,
        size_t n_this_cycle,
        size_t n_threads,
        span<const span<const UpdateRecord>> worker_spans
    ) {
        solver.reduceCycleRecordsDealOrder(n_this_cycle, n_threads, worker_spans);
    }

    static void reduceSharded(
        ParallelHollowMCCFR& solver,
        size_t n_this_cycle,
        size_t n_threads,
        span<const span<const UpdateRecord>> worker_spans
    ) {
        solver.reduceCycleRecordsSharded(n_this_cycle, n_threads, worker_spans);
    }

    static vector<ParallelHollowMCCFRWorker>& workers(ParallelHollowMCCFR& solver) {
        return solver.workers_;
    }

    static size_t& globalTrainingIndex(ParallelHollowMCCFR& solver) {
        return solver.global_training_index_;
    }

    static void loadWorkerRecords(
        ParallelHollowMCCFRWorker& worker,
        vector<UpdateRecord> records
    ) {
        worker.update_records_ = std::move(records);
        worker.n_update_records_ = worker.update_records_.size();
        worker.deal_record_ends_ = {worker.n_update_records_};
    }

    static span<const UpdateRecord> workerRecords(const ParallelHollowMCCFRWorker& worker) {
        return worker.getUpdateRecords();
    }

    static void partitionWorkerRecordsByShard(
        ParallelHollowMCCFRWorker& worker,
        size_t n_shards
    ) {
        worker.partitionRecordsByShard(n_shards);
    }

    static span<const UpdateRecord> workerDealRecords(
        const ParallelHollowMCCFRWorker& worker,
        size_t batch_deal_index
    ) {
        return worker.dealRecords(batch_deal_index);
    }

    static size_t workerRecordCount(const ParallelHollowMCCFRWorker& worker) {
        return worker.n_update_records_;
    }
};

}  // namespace hollow_mccfr
