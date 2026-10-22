#pragma once

#include <array>
#include <atomic>
#include <cassert>
#include <memory>
#include <optional>
#include <span>
#include <vector>
#include "hand_data/stage.h"
#include "solver/misc_utils/live_players_idx.h"
#include "solver/round_cards/joint_hand_range.h"
#include "solver/mccfr/bucketed_cfr_data.h"
#include "solver/mccfr/update_record.h"
#include "solver/round_cards/cards_data_interface.h"
#include "solver/round_cards/card_sampler.h"
#include "community_cards.h"
#include "solver/round_cards/player_equity_lookup.h"
#include "solver/hollow_node/hollow_round_node.h"
#include "solver/straregy_key/cards_key_registry.h"

using namespace std;

namespace hollow_mccfr {

struct ParallelHollowMCCFRWorkerEquityLookupTestAccess;

struct UpdateRecordPoolStats {
    // High-water mark of the pool's logical occupancy (n_update_records_), sampled
    // within the per-sync scope the pool is reset on. Directly comparable against
    // peak_record_capacity: the gap is the slack the pool carries.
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
        shared_ptr<const CardsKeyRegistry> cards_key_registry,
        shared_ptr<IEquityMap> equity_map,
        // Master seed for the per-deal RNG streams
        // deal seed is based on this seed and the deal's index
        // nullopt seeds from random_device (old behavior).
        optional<uint64_t> master_seed = nullopt,
        // Zero disables merge-group reduction (serial worker-order reduction).
        size_t n_merge_groups = 0
    );

    void run(size_t n_preflop_samples, size_t batch_size = 1, bool parallel = true);

    size_t nMergeGroups() const { return n_merge_groups_; }

    struct Stats {
        size_t records_accumulated = 0;

        size_t cycles = 0;
        size_t deals_executed = 0;

        // Actual OpenMP team size from the last run
        size_t n_run_threads = 0;
        
        double run_wall_time_s = 0.0;

        // Per-cycle wall time, includes barrier wait
        double traversal_phase_wall_time_s = 0.0;
        double reduction_wall_time_s = 0.0;
        
        // Total traversal worker busy time
        double traversal_busy_time_s = 0.0;
        vector<double> traversal_busy_time_by_thread_s;

        // Aggregate time workers spend waiting for the slowest worker
        double traversal_wait_slowest_time_s = 0.0;

        vector<UpdateRecordPoolStats> worker_record_pool_stats;
    };

    const Stats& stats() const { return stats_; }

    // Without reset, counters and timers accumulate across run() calls
    void resetStats() { stats_ = {}; }

    // One traversal per alive player per deal; derived, not counted.
    size_t targetTraversalsExecuted() const {
        return stats_.deals_executed * n_alive_players_;
    }

    struct TestAccess;
private:
    ParallelHollowMCCFRWorker makeWorker(
        uint64_t action_rng_seed,
        uint64_t card_sampler_seed
    );

    void accumulateUpdateRecords(span<const UpdateRecord> records);

    // Return the number of records accumulated, for stats_.records_accumulated.
    size_t reduceWorkersRecords(size_t n_workers);

    void mergeUpdatesSerialForTest(size_t n_workers);

    void mergeUpdatesGroupedSerialForTest(size_t n_workers);

    size_t mergeUpdatesGroup(
        size_t group_idx,
        size_t n_workers
    );

    
    void initCycleState();
    void finalizeCycleState();

    // Per-run training loop state
    size_t current_run_n_threads_ = 0;
    size_t batch_size_ = 1;
    size_t remaining_ = 0;
    size_t n_deals_per_cycle_ = 0;
    size_t n_deals_this_cycle_ = 0;
    size_t cycle_base_index_ = 0;
    bool done_ = false;

    // alignas(64) on this and the following variable guarantee an own cache line (cache unit)
    // atomic write invalidate the whole line, not isolating it disrupts other fields access
    // one core writing would force all others to re-read all variables residing in the line
    // isolating atomic in its own line avoid this 
    alignas(64) atomic<size_t> cycle_deal_counter_{0};

    // Per-deal RNG seeds of the current cycle
    // alignas is relevant to the atomic counter above it
    alignas(64) vector<uint64_t> cycle_action_seeds_;
    vector<uint64_t> cycle_card_seeds_;


    rng::SplitMix64 seed_maker_;

    shared_ptr<HollowActionNode> root_node_;
    shared_ptr<BucketedCFRData> cfr_data_;
    LivePlayersIdx alive_players_idx_;
    JointHandRange::HandRangeData preflop_hands_;
    vector<uint8_t> fixed_community_cards_;
    shared_ptr<const CardsKeyRegistry> cards_key_registry_;
    shared_ptr<IEquityMap> equity_map_;
    vector<ParallelHollowMCCFRWorker> workers_;
    size_t max_total_n_actions_ = 0;
    size_t n_alive_players_ = 0;

    size_t global_training_index_ = 0;
    size_t n_merge_groups_ = 0;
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
        const shared_ptr<const CardsKeyRegistry>& cards_key_registry,
        const shared_ptr<IEquityMap>& equity_map,
        const LivePlayersIdx& alive_players_idx,
        size_t max_total_n_actions,
        uint64_t action_rng_seed,
        uint64_t card_sampler_seed,
        size_t n_merge_groups
    );

    void runAllSeatsOneCardsSample(
        const vector<Hand>& sampled_alive_hands,
        const vector<uint8_t>& fixed_community_cards
    );

    void reseed(uint64_t action_seed, uint64_t card_seed);

    // reset the records - the vector keeps its capacity; only logical counts clears
    void resetUpdateRecords();

    span<const UpdateRecord> getUpdateRecords() const {
        return span<const UpdateRecord>(
            update_records_.data(), n_update_records_
        );
    }

    const vector<vector<uint32_t>>& mergeGroupRecordIndices() const {
        return merge_group_record_indices_;
    }

    UpdateRecordPoolStats getRecordPoolStats() const;

    struct TraversalFrame {
        enum class Phase : uint8_t {
            TraverseChildren,
            Finalize
        };

        const HollowRoundNode* node = nullptr;
        Phase phase = Phase::TraverseChildren;
        double active_player_reach_probability = 1.0;
        size_t sampled_child_idx = 0;

        uint32_t action_key_id = ActionKeyRegistry::INVALID_ID;
        // we build a catalog of cards key ids for each player stage once per deal
        // the frame's id is taken from the cards_key_ids_by_player_ catalog entry
        uint32_t cards_key_id = CardsKeyRegistry::INVALID_ID;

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
        const HollowTerminalNodeShowdown* castShowdownNode() const {
            assert(node && node->isShowdown());
            return static_cast<const HollowTerminalNodeShowdown*>(node);
        }
        const HollowTerminalNodeFold* castFoldNode() const {
            assert(node && node->isTerminal() && !node->isShowdown());
            return static_cast<const HollowTerminalNodeFold*>(node);
        }
    };

    // use references to the parent object (it outlives every run)
    const shared_ptr<HollowActionNode>& root_node_;
    const shared_ptr<const CardsKeyRegistry>& cards_key_registry_;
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
    // This is dependent on the use of ActionHistoryKey class, loseless action history
    vector<UpdateRecord> update_records_;
    size_t n_update_records_ = 0;
    size_t n_merge_groups_ = 0;
    vector<vector<uint32_t>> merge_group_record_indices_;
    UpdateRecordPoolStats pool_stats_;

    #ifndef NDEBUG
    struct DealUpdateKey {
        uint32_t action_key_id;
        uint32_t cards_key_id;

        bool operator==(const DealUpdateKey& other) const {
            return action_key_id == other.action_key_id && cards_key_id == other.cards_key_id;
        }
    };
    struct DealUpdateKeyHash {
        size_t operator()(const DealUpdateKey& key) const {
            return HashUtils::hashCombine(
                size_t(key.action_key_id), size_t(key.cards_key_id)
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
    array<CardsKeyIdsByStages, 2> cards_key_ids_by_player_{};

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
        uint32_t action_key_id, uint32_t cards_key_id, size_t n_actions
    );
    void trackRecordPoolGrowth(size_t old_capacity);

    void pushLastRecordMergeGroupIndex();

    // Modulo leaves the groups unbalanced in record count, but
    // the dynamic merge schedule is not worth the effort (tested)
    static inline size_t getMergeGroupIndex(const UpdateRecord& record, size_t n_merge_groups) {
        return record.action_key_id % n_merge_groups;
    }
    
    uint32_t cardsKeyIdForPlayerStage(int player, Stage stage) const;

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

}  // namespace hollow_mccfr
