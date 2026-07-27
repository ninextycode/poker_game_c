#include "solver/mccfr/parallel_mccfr.h"
#include "hand_data/hand.h"
#include "hand_data/stage.h"
#include "solver/hollow_node/hollow_round_node.h"
#include "utils.h"

#include <algorithm>
#include <chrono>
#include <iostream>
#include <omp.h>

using namespace std;

namespace {

vector<int> deadPlayersFromRanges(const vector<optional<HandRange>>& ranges) {
    vector<int> dead_players;
    for (size_t p = 0; p < ranges.size(); ++p) {
        if (!ranges[p].has_value()) {
            dead_players.push_back(int(p));
        }
    }
    return dead_players;
}


// For every root-to-leaf path, sums the number of actions (children) of each
// action node along the path; returns the maximum such sum over all paths.
size_t getMaxActionsRootToLeaf(const shared_ptr<HollowRoundNode>& node) {
    if (node == nullptr || node->isTerminal()) {
        return 0;
    }
    
    const auto* action_node = static_cast<const HollowActionNode*>(node.get());
    const vector<shared_ptr<HollowRoundNode>>& children = action_node->getChildren();

    size_t best_subpath = 0;
    for (const shared_ptr<HollowRoundNode>& child : children) {
        best_subpath = max(best_subpath, getMaxActionsRootToLeaf(child));
    }
    return children.size() + best_subpath;
}


void logDealKeyCollisionDebug() {
    #ifndef NDEBUG
    static bool logged = false;
    if (logged) { return; }
    logged = true;
    cerr <<
        "[ParallelHollowMCCFR] debug build: per-deal update-key collision checks are ON "
        "(assert on duplicate strategy keys across target traversals in one deal)\n";
    #endif
}

}  // namespace

using namespace hollow_mccfr;

ParallelHollowMCCFR::ParallelHollowMCCFR(
    shared_ptr<HollowActionNode> root_node,
    shared_ptr<BucketedCFRData> cfr_data,
    const vector<optional<HandRange>>& ranges,
    vector<uint8_t> fixed_community_cards,
    shared_ptr<ICardsClusterKeyMap> cluster_cards_keys_map,
    shared_ptr<IEquityMap> equity_map,
    optional<uint64_t> master_seed
) :
    seed_maker_(master_seed),
    root_node_(std::move(root_node)),
    cfr_data_(std::move(cfr_data)),
    alive_players_idx_(ranges.size(), deadPlayersFromRanges(ranges)),
    preflop_hands_(JointHandRange(ranges, fixed_community_cards).getHandRangeData()),
    fixed_community_cards_(std::move(fixed_community_cards)),
    cluster_cards_keys_map_(std::move(cluster_cards_keys_map)),
    equity_map_(std::move(equity_map))
{
    max_total_n_actions_ = getMaxActionsRootToLeaf(root_node_);
    n_alive_players_ = alive_players_idx_.nAlive();
}

ParallelHollowMCCFRWorker ParallelHollowMCCFR::makeWorker(
    uint64_t action_rng_seed,
    uint64_t card_sampler_seed
) {
    return ParallelHollowMCCFRWorker(
        root_node_,
        cfr_data_,
        cluster_cards_keys_map_,
        equity_map_,
        alive_players_idx_,
        max_total_n_actions_,
        action_rng_seed,
        card_sampler_seed
    );
}

bool ParallelHollowMCCFR::accumulateUpdateRecord(const UpdateRecord& record) {
    bool inserted = cfr_data_->accumulateUpdateRecord(record);
    ReduceStatsDelta delta;
    delta.records_accumulated = 1;
    if (inserted) {
        delta.strategy_entries_created = 1;
    } else {
        delta.strategy_entries_updated = 1;
    }
    mergeReduceStats(delta);
    if (track_records_per_action_id_
        && record.action_id < stats_.records_per_action_id.size()) {
        ++stats_.records_per_action_id[record.action_id];
    }
    return inserted;
}

ParallelHollowMCCFR::ReduceStatsDelta
ParallelHollowMCCFR::accumulateUpdateRecordNoStats(const UpdateRecord& record) {
    bool inserted = cfr_data_->accumulateUpdateRecord(record);
    ReduceStatsDelta delta;
    delta.records_accumulated = 1;
    if (inserted) {
        delta.strategy_entries_created = 1;
    } else {
        delta.strategy_entries_updated = 1;
    }
    return delta;
}

void ParallelHollowMCCFR::mergeReduceStats(const ReduceStatsDelta& delta) {
    stats_.records_accumulated += delta.records_accumulated;
    stats_.strategy_entries_created += delta.strategy_entries_created;
    stats_.strategy_entries_updated += delta.strategy_entries_updated;
}

void ParallelHollowMCCFR::reduceCycleRecordsDealOrder(
    size_t n_this_cycle,
    size_t n_threads,
    span<const span<const UpdateRecord>> worker_spans
) {
    (void)worker_spans;
    for (size_t batch_i = 0; batch_i < samples_per_worker_per_sync_; ++batch_i) {
        for (size_t worker_idx = 0; worker_idx < n_threads; ++worker_idx) {
            size_t cycle_deal_idx = worker_idx + batch_i * n_threads;
            if (cycle_deal_idx >= n_this_cycle) {
                continue;
            }
            span<const UpdateRecord> deal_records =
                workers_[worker_idx].dealRecords(batch_i);
            for (const UpdateRecord& record : deal_records) {
                accumulateUpdateRecord(record);
            }
        }
    }
}

void ParallelHollowMCCFR::reduceCycleRecordsSharded(
    size_t n_this_cycle,
    size_t n_threads,
    span<const span<const UpdateRecord>> worker_spans
) {
    (void)n_this_cycle;
    (void)worker_spans;
    size_t n_shards = n_reduction_shards_;
    assert(n_shards > 0);

    #pragma omp for schedule(dynamic)
    for (size_t shard = 0; shard < n_shards; ++shard) {
        ReduceStatsDelta shard_stats;
        for (size_t worker_idx = 0; worker_idx < n_threads; ++worker_idx) {
            const vector<uint32_t>& shard_indices =
                workers_[worker_idx].shardRecordIndices()[shard];
            if (shard_indices.empty()) {
                continue;
            }
            span<const UpdateRecord> records = workers_[worker_idx].getUpdateRecords();
            for (uint32_t record_idx : shard_indices) {
                ReduceStatsDelta delta =
                    accumulateUpdateRecordNoStats(records[record_idx]);
                shard_stats.records_accumulated += delta.records_accumulated;
                shard_stats.strategy_entries_created += delta.strategy_entries_created;
                shard_stats.strategy_entries_updated += delta.strategy_entries_updated;
            }
        }

        #pragma omp critical(parallel_mccfr_stats_merge)
        {
            mergeReduceStats(shard_stats);
        }
    }
}

void ParallelHollowMCCFR::advanceCycleCounters(
    size_t n_this_cycle, size_t n_deals_per_cycle
) {
    global_training_index_ += n_this_cycle;
    stats_.deals_executed += n_this_cycle;
    stats_.target_traversals_executed += n_this_cycle * n_alive_players_;
    ++stats_.cycles;
    if (n_this_cycle < n_deals_per_cycle) {
        ++stats_.partial_cycles;
    }
}

void ParallelHollowMCCFR::recordCyclePhaseStats(
    double cycle_wall_t0,
    double cycle_trav_wall_s,
    double cycle_red_wall_s
) {
    double cycle_wall_t1 = omp_get_wtime();
    double cycle_total_s = cycle_wall_t1 - cycle_wall_t0;
    stats_.traversal_wall_time_s += cycle_trav_wall_s;
    stats_.reduction_wall_time_s += cycle_red_wall_s;
    stats_.synchronization_wall_time_s +=
        cycle_total_s - cycle_trav_wall_s - cycle_red_wall_s;
}

void ParallelHollowMCCFR::run(size_t n_preflop_samples, bool parallel) {
    if (n_preflop_samples == 0) {
        return;
    }

    logDealKeyCollisionDebug();

    size_t n_threads_requested = parallel ? omp_get_max_threads() : 1;

    size_t n_preflop_hands = preflop_hands_.joint_hands.size();
    // action_buckets_ is sized at registry build and must not resize during run().
    assert(cfr_data_->actionBuckets().size() == cfr_data_->registry().size());

    workers_.reserve(n_threads_requested);
    while (workers_.size() < n_threads_requested) {
        workers_.push_back(makeWorker(
            seed_maker_.uniform64(),
            seed_maker_.uniform64()
        ));
    }

    if (track_records_per_action_id_) {
        stats_.records_per_action_id.assign(cfr_data_->registry().size(), 0);
    }
    stats_.worker_record_pool_stats.assign(n_threads_requested, {});

    size_t remaining = n_preflop_samples;
    vector<span<const UpdateRecord>> worker_spans(n_threads_requested);
    size_t n_threads = n_threads_requested;

    while (remaining > 0) {
        size_t n_deals_per_cycle = samples_per_worker_per_sync_ * n_threads;
        size_t n_this_cycle = min(remaining, n_deals_per_cycle);
        // §13.1: parallel traverse, then reduce outside the traversal team.
        double cycle_wall_t0 = omp_get_wtime();
        double traverse_busy_this_cycle = 0.0;

        #pragma omp parallel if (parallel) num_threads(n_threads_requested) \
            reduction(+:traverse_busy_this_cycle)
        {
            const size_t team_size = omp_get_num_threads();
            size_t worker_idx = omp_get_thread_num();

            if (worker_idx < team_size) {
                workers_[worker_idx].beginSynchronizationBatch();
                double traversal_start = omp_get_wtime();
                ParallelHollowMCCFRWorker& worker = workers_[worker_idx];
                for (size_t batch_i = 0; batch_i < samples_per_worker_per_sync_; ++batch_i) {
                    size_t cycle_deal_idx = worker_idx + batch_i * team_size;
                    if (cycle_deal_idx >= n_this_cycle) {
                        break;
                    }

                    size_t current_training_idx = global_training_index_ + cycle_deal_idx;
                    size_t current_preflop_idx = current_training_idx % n_preflop_hands;

                    const vector<Hand>& sampled_alive_hands =
                        preflop_hands_.joint_hands[current_preflop_idx];
                    worker.runAllSeatsOneCardsSample(
                        sampled_alive_hands,
                        fixed_community_cards_
                    );
                    worker.markDealRecordsComplete();
                }

                worker_spans[worker_idx] = worker.getUpdateRecords();
                if (n_reduction_shards_ > 0) {
                    worker.partitionRecordsByShard(n_reduction_shards_);
                }
                traverse_busy_this_cycle += omp_get_wtime() - traversal_start;
            }
        }

        double cycle_trav_wall_s = omp_get_wtime() - cycle_wall_t0;
        span<const span<const UpdateRecord>> worker_span_view =
            span<const span<const UpdateRecord>>(worker_spans.data(), n_threads);

        double reduction_t0 = omp_get_wtime();
        if (n_reduction_shards_ > 0) {
            #pragma omp parallel num_threads(n_threads)
            {
                reduceCycleRecordsSharded(n_this_cycle, n_threads, worker_span_view);
            }
        } else {
            reduceCycleRecordsDealOrder(n_this_cycle, n_threads, worker_span_view);
        }
        double cycle_red_wall_s = omp_get_wtime() - reduction_t0;

        stats_.traversal_busy_time_s += traverse_busy_this_cycle;
        remaining -= n_this_cycle;
        advanceCycleCounters(n_this_cycle, n_deals_per_cycle);
        recordCyclePhaseStats(cycle_wall_t0, cycle_trav_wall_s, cycle_red_wall_s);
    }

    for (size_t i = 0; i < n_threads_requested; ++i) {
        stats_.worker_record_pool_stats[i] = workers_[i].recordPoolStats();
    }

    stats_.traversal_compute_time_s = stats_.traversal_busy_time_s;
    stats_.updates_accumulation_time_s = stats_.reduction_wall_time_s;
}

// ========================================================
// ParallelHollowMCCFRWorker
// ========================================================

ParallelHollowMCCFRWorker::ParallelHollowMCCFRWorker(
    const shared_ptr<HollowActionNode>& root_node,
    shared_ptr<const BucketedCFRData> cfr_data,
    const shared_ptr<ICardsClusterKeyMap>& cluster_cards_keys_map,
    const shared_ptr<IEquityMap>& equity_map,
    const LivePlayersIdx& alive_players_idx,
    size_t max_total_n_actions,
    uint64_t action_rng_seed,
    uint64_t card_sampler_seed
) :
    root_node_(root_node),
    cluster_cards_keys_map_(cluster_cards_keys_map),
    equity_map_(equity_map),
    alive_players_idx_(alive_players_idx),
    cfr_data_(std::move(cfr_data)),
    action_rng_(action_rng_seed),
    card_sampler_(card_sampler_seed),
    strategy_buffer_(max_total_n_actions, 0.0),
    child_values_buffer_(max_total_n_actions, 0.0),
    first_cards_key_stage_(root_node_->getCurrentStage()),
    last_cards_key_stage_(Stage::RIVER)
{
    if (alive_players_idx_.nAlive() != 2) {
        throw invalid_argument(
            "ParallelHollowMCCFRWorker: only two alive players are supported"
        );
    }
    player_seats_ = {
        alive_players_idx_.sIdx(0),
        alive_players_idx_.sIdx(1)
    };
}

void ParallelHollowMCCFRWorker::beginSynchronizationBatch() {
    // Sync-scoped only (§13.2.1): logical record count and batch bookkeeping.
    n_update_records_ = 0;
    deal_record_ends_.clear();
    shard_record_indices_.clear();
}

void ParallelHollowMCCFRWorker::markDealRecordsComplete() {
    deal_record_ends_.push_back(n_update_records_);
    pool_stats_.peak_record_count = max(pool_stats_.peak_record_count, n_update_records_);
}

span<const UpdateRecord> ParallelHollowMCCFRWorker::dealRecords(
    size_t batch_deal_index
) const {
    if (batch_deal_index >= deal_record_ends_.size()) {
        return span<const UpdateRecord>();
    }
    size_t begin = batch_deal_index == 0 ? 0 : deal_record_ends_[batch_deal_index - 1];
    size_t end = deal_record_ends_[batch_deal_index];
    return span<const UpdateRecord>(
        update_records_.data() + begin, end - begin
    );
}

void ParallelHollowMCCFRWorker::ensureShardRecordIndicesCapacity(size_t n_shards) {
    if (shard_record_indices_.size() != n_shards) {
        shard_record_indices_.resize(n_shards);
    }
    for (vector<uint32_t>& shard_indices : shard_record_indices_) {
        shard_indices.clear();
    }
}

void ParallelHollowMCCFRWorker::partitionRecordsByShard(size_t n_shards) {
    ensureShardRecordIndicesCapacity(n_shards);
    span<const UpdateRecord> records = getUpdateRecords();
    for (uint32_t i = 0; i < records.size(); ++i) {
        size_t shard = records[i].action_id % n_shards;
        shard_record_indices_[shard].push_back(i);
    }
}

WorkerRecordPoolStats ParallelHollowMCCFRWorker::recordPoolStats() const {
    WorkerRecordPoolStats stats = pool_stats_;
    stats.peak_record_capacity = max(stats.peak_record_capacity, update_records_.size());
    stats.peak_record_count = max(stats.peak_record_count, n_update_records_);
    return stats;
}

void ParallelHollowMCCFRWorker::trackRecordPoolGrowth(
    size_t old_capacity, size_t new_capacity
) {
    if (new_capacity > old_capacity) {
        ++pool_stats_.growth_events;
        pool_stats_.peak_record_capacity = max(pool_stats_.peak_record_capacity, new_capacity);
    }
}


size_t ParallelHollowMCCFRWorker::sampleAction(span<const double> strategy) {
    double r = action_rng_.uniform01();
    for (size_t i = 0; i < strategy.size() - 1; ++i) {
        r -= strategy[i];
        if (r < 0.0) return i;
    }
    return strategy.size() - 1;
}


ParallelHollowMCCFRWorker::TraversalFrame&
ParallelHollowMCCFRWorker::getStackTopFrame() {
    return stack_frames_[stack_depth_ - 1];
}

void ParallelHollowMCCFRWorker::popStackFrame() {
    if (stack_depth_ == 0) {
        throw logic_error("ParallelHollowMCCFRWorker: popStackFrame on empty stack");
    }
    TraversalFrame& top_frame = stack_frames_[stack_depth_ - 1];
    releaseFrameChildData(top_frame.strategy.size());
    stack_depth_--;
}

void ParallelHollowMCCFRWorker::allocateFrameChildData(
    TraversalFrame& frame, size_t n_actions
) {
    size_t end = next_child_data_offset_ + n_actions;
    if (end > strategy_buffer_.size() || end > child_values_buffer_.size()) {
        throw logic_error(
            "ParallelHollowMCCFRWorker: frame child-data request exceeds preallocated buffer"
        );
    }
    frame.strategy = span<double>(
        strategy_buffer_.data() + next_child_data_offset_, n_actions
    );
    frame.child_values = span<double>(
        child_values_buffer_.data() + next_child_data_offset_, n_actions
    );
    next_child_data_offset_ = end;
}

void ParallelHollowMCCFRWorker::releaseFrameChildData(size_t n_actions) {
    if (n_actions > next_child_data_offset_) {
        throw logic_error(
            "ParallelHollowMCCFRWorker: cannot release more child data than was taken"
        );
    }
    next_child_data_offset_ -= n_actions;
}

void ParallelHollowMCCFRWorker::resetWorkerForDeal(
    const vector<Hand>& sampled_alive_hands,
    const vector<uint8_t>& fixed_community_cards
) {
    #ifndef NDEBUG
    // Per-deal uniqueness; same key across deals in one batch is legal.
    deal_keys_debug_.clear();
    #endif

    for (size_t alive_i = 0; alive_i < 2; ++alive_i) {
        seat_hands_[alive_i] = sampled_alive_hands[alive_i];
    }

    // resample cards
    card_sampler_.resetAllCards();
    for (size_t alive_i = 0; alive_i < 2; ++alive_i) {
        const Hand& hand = seat_hands_[alive_i];
        card_sampler_.burnCards(span<const uint8_t>(hand.data(), hand.size()));
    }
    card_sampler_.burnCards(fixed_community_cards);
    array<uint8_t, 5> sampled_board{};
    copy(
        fixed_community_cards.begin(),
        fixed_community_cards.end(),
        sampled_board.begin()
    );
    card_sampler_.sampleCards(
        span<uint8_t>(
            sampled_board.data() + fixed_community_cards.size(),
            5 - fixed_community_cards.size()
        )
    );
    community_cards_ = CommunityCards(span<const uint8_t>(sampled_board.data(), sampled_board.size()));

    for (optional<HeadsUpPlayerEquityLookup>& lookup : player_equity_stage_) {
        lookup.reset();
    }

    // populate/overwrite (alive rank, stage) -> key data
    // eager, not lazy, because preflop to river keys are computed in one call
    span<const uint8_t> full_board = community_cards_;
    for (size_t alive_i = 0; alive_i < 2; ++alive_i) {
        cards_keys_by_player_[alive_i] = cluster_cards_keys_map_->getClusterCardsKeys(
            seat_hands_[alive_i],
            full_board,
            first_cards_key_stage_,
            last_cards_key_stage_
        );
    }
}

const CardsClusterKey& ParallelHollowMCCFRWorker::cardsKeyForPlayerStage(
    int player_idx, Stage stage
) const {
    return cards_keys_by_player_[alive_players_idx_.aIdx(player_idx)].at(stage).value();
}

const IPlayerEquityLookup& ParallelHollowMCCFRWorker::getPlayerEquityLookupForStage(
    Stage stage
) {
    if (stage == SHOWDOWN) {
        stage = RIVER;
    }
    optional<HeadsUpPlayerEquityLookup>& lookup = player_equity_stage_[stage];
    if (!lookup.has_value()) {
        size_t n_board = nCardsOnStage(stage);
        span<const uint8_t> board = community_cards_.span().subspan(0, n_board);
        double first_eq = equity_map_->getEquityFirstPlayer(
            seat_hands_[0],
            seat_hands_[1],
            board
        );
        lookup.emplace(player_seats_[0], player_seats_[1], first_eq);
    }
    return *lookup;
}

void ParallelHollowMCCFRWorker::runAllSeatsOneCardsSample(
    const vector<Hand>& sampled_alive_hands,
    const vector<uint8_t>& fixed_community_cards
) {
    resetWorkerForDeal(sampled_alive_hands, fixed_community_cards);

    for (size_t alive_i = 0; alive_i < 2; ++alive_i) {
        runCfrTraversal(player_seats_[alive_i]);
    }
}

void ParallelHollowMCCFRWorker::runCfrTraversal(int active_player_seat) {
    active_player_seat_ = active_player_seat;

    // reset the stack and child-data offset
    // these resets are per each player, not per worker run
    stack_depth_ = 0;
    next_child_data_offset_ = 0;

    pushStackFrame(root_node_.get(), 1.0);

    while (stack_depth_ > 0) {
        TraversalFrame& frame = getStackTopFrame();

        switch (frame.phase) {
            case TraversalFrame::Phase::TraverseChildren:
                processFrameNodeNextChild(frame);
                break;
            case TraversalFrame::Phase::Finalize:
                finalizeFrame(frame);
                break;
        }
    }
}


void ParallelHollowMCCFRWorker::initializeFrame(
    TraversalFrame& frame,
    const HollowRoundNode* node,
    double reach_probability
) {
    frame.node = node;
    frame.active_player_reach_probability = reach_probability;
    frame.sampled_child_idx = 0;
    frame.action_id = ActionKeyRegistry::INVALID_ID;
    frame.cards_key = nullptr;
    frame.strategy = span<double>{};
    frame.child_values = span<double>{};
    frame.n_assigned_child_values = 0;
    frame.node_value = 0.0;

    if (frame.node->isTerminal()) {
        frame.node_value = getActivePlayerTerminalValue(frame);
        popFrameAndPropagateValue();
    } else {
        if (frame.castActionNode()->getCurrentPlayer() == active_player_seat_) {
            initializeActivePlayerFrame(frame);
        } else {
            initializeOpponentFrame(frame);
        }
        frame.phase = TraversalFrame::Phase::TraverseChildren;
    }
}

double ParallelHollowMCCFRWorker::getActivePlayerTerminalValue(const TraversalFrame& frame) {
    if (frame.node->isShowdown()) {
        const auto* showdown_node = frame.castShowdownNode();
        return showdown_node->getPlayerEV(
            active_player_seat_,
            getPlayerEquityLookupForStage(showdown_node->getCurrentStage())
        );
    } else { // if not showdown node, then fold node
        return frame.castFoldNode()->getPlayerEV(active_player_seat_);
    }
}

void ParallelHollowMCCFRWorker::initializeActivePlayerFrame(TraversalFrame& frame) {
    initializeFrameKeyAndStrategy(frame);
}

void ParallelHollowMCCFRWorker::initializeOpponentFrame(TraversalFrame& frame) {
    initializeFrameKeyAndStrategy(frame);
    frame.sampled_child_idx = sampleAction(frame.strategy);
}

void ParallelHollowMCCFRWorker::initializeFrameKeyAndStrategy(TraversalFrame& frame) {
    const auto* action_node = frame.castActionNode();
    Stage stage = action_node->getCurrentStage();
    frame.action_id = action_node->getActionId();
    frame.cards_key = &cardsKeyForPlayerStage(action_node->getCurrentPlayer(), stage);

    size_t n_actions = action_node->getChildren().size();
    allocateFrameChildData(frame, n_actions);
    if (optional<const RegretData*> regret = cfr_data_->findRegret(
            frame.action_id, *frame.cards_key
        )) {
        strategy_utils::normalizeStrategy((*regret)->getRegretSum(), frame.strategy);
    } else {
        strategy_utils::assignUniformStrategy(frame.strategy);
    }
}


void ParallelHollowMCCFRWorker::processFrameNodeNextChild(TraversalFrame& frame) {
    // Only action nodes reach the child-traversal phase.
    const auto* action_node = frame.castActionNode();

    if (action_node->getCurrentPlayer() == active_player_seat_) {  // active player frame
        size_t next_child_idx = frame.n_assigned_child_values;
        if (next_child_idx < action_node->getChildren().size()) {
            pushActivePlayerChildFrame(frame, next_child_idx);
        } else {
            frame.phase = TraversalFrame::Phase::Finalize;
        }
    } else {  // opponent frame
        if (frame.n_assigned_child_values == 0) {
            pushSampledOpponentChildFrame(frame);
        } else {
            frame.phase = TraversalFrame::Phase::Finalize;
        }
    }
}

void ParallelHollowMCCFRWorker::pushActivePlayerChildFrame(
    TraversalFrame& frame, size_t child_idx
) {
    const vector<shared_ptr<HollowRoundNode>>& children =
        frame.castActionNode()->getChildren();
    double child_probability = frame.strategy[child_idx];
    double child_reach_probability =
        frame.active_player_reach_probability * child_probability;
    pushStackFrame(children[child_idx].get(), child_reach_probability);
}

void ParallelHollowMCCFRWorker::pushSampledOpponentChildFrame(TraversalFrame& frame) {
    const vector<shared_ptr<HollowRoundNode>>& children =
        frame.castActionNode()->getChildren();
    pushStackFrame(
        children[frame.sampled_child_idx].get(),
        frame.active_player_reach_probability
    );
}

void ParallelHollowMCCFRWorker::pushStackFrame(
    const HollowRoundNode* node, double reach_probability
) {
    // Dynamically expand but never shrink the frame stack to avoid reallocations.
    if (stack_depth_ == stack_frames_.size()) {
        stack_frames_.emplace_back();
    }
    TraversalFrame& frame = stack_frames_[stack_depth_];
    stack_depth_++;
    initializeFrame(frame, node, reach_probability);
}

void ParallelHollowMCCFRWorker::finalizeFrame(TraversalFrame& frame) {
    const auto* action_node = frame.castActionNode();
    if (action_node->getCurrentPlayer() == active_player_seat_) {
        finalizeActivePlayerFrame(frame);
    } else {
        finalizeOpponentFrame(frame);
    }
}

void ParallelHollowMCCFRWorker::finalizeActivePlayerFrame(TraversalFrame& frame) {
    assert(frame.cards_key != nullptr);
    assert(frame.action_id != ActionKeyRegistry::INVALID_ID);
    size_t n_actions = frame.strategy.size();

    #ifndef NDEBUG
    DealUpdateKey debug_key{frame.action_id, *frame.cards_key};
    auto [_, inserted] = deal_keys_debug_.insert(debug_key);
    assert(inserted);
    #endif

    UpdateRecord& record = getNextUpdateRecordEntry(
        frame.action_id, *frame.cards_key, n_actions
    );

    // The main MCCFR compute code

    // At iteration t, CFR:
    // - Computes the current strategy sigma^t from regret sums R^t
    // - Uses sigma^t during the traversal
    // - Adds sigma^t (weighted by reach) to the cumulative/average strategy
    // - Updates regrets to R^{t+1}

    // The average strategy should track
    // what was actually played this iteration — sigma^t
    // not the strategy you get after applying this iteration’s regret update
    // Accumulate the played strategy (sigma^t) before updating regrets. Otherwise,
    // the regret update would use sigma^{t+1} from the new regret sums.

    // cumulative strategy delta = regretsum_strategy * weight
    // "how much main learning target strategy values change now"
    // weight = active_player_reach_probability
    double cumstrat_weight = frame.active_player_reach_probability;
    for (size_t i = 0; i < n_actions; i++) {
        record.update.cumulative_strategy_delta[i] = frame.strategy[i] * cumstrat_weight;
    }

    // node value is needed for the instant regret and for the parent node
    frame.node_value = 0.0;
    for (size_t i = 0; i < n_actions; i++) {
        frame.node_value += frame.strategy[i] * frame.child_values[i];
    }

    // Calculate the instant regret here, the only place where we need it.
    // double regret_weight = 1.0;
    // instant regret: child_value[i] - node_value
    for (size_t i = 0; i < n_actions; i++) {
        record.update.regret_delta[i] = frame.child_values[i] - frame.node_value;
    }

    ++n_update_records_;

    popFrameAndPropagateValue();
}


UpdateRecord& ParallelHollowMCCFRWorker::getNextUpdateRecordEntry(
    ActionId action_id, CardsClusterKey cards_key, size_t n_actions
) {
    // increase the size of the update records stack if needed
    // return the last entry, for it to be filled with 
    // the new update record - with cumulative_strategy_delta and regret_delta
    if (n_update_records_ == update_records_.size()) {
        size_t old_capacity = update_records_.size();
        update_records_.emplace_back(action_id, std::move(cards_key), n_actions);
        trackRecordPoolGrowth(old_capacity, update_records_.size());
        return update_records_.back();
    } else {
        UpdateRecord& slot = update_records_[n_update_records_];
        slot.action_id = action_id;
        slot.cards_key = std::move(cards_key);
        size_t old_regret_cap = slot.update.regret_delta.capacity();
        size_t old_cum_cap = slot.update.cumulative_strategy_delta.capacity();
        slot.update.resize(n_actions);
        if (slot.update.regret_delta.capacity() > old_regret_cap
            || slot.update.cumulative_strategy_delta.capacity() > old_cum_cap) {
            ++pool_stats_.growth_events;
        }
        return slot;
    }
}


void ParallelHollowMCCFRWorker::finalizeOpponentFrame(TraversalFrame& frame) {
    frame.node_value = frame.child_values[0];
    popFrameAndPropagateValue();
}


void ParallelHollowMCCFRWorker::popFrameAndPropagateValue() {
    double value = getStackTopFrame().node_value;
    popStackFrame();
    if (stack_depth_ == 0) {
        return;
    }

    // we just popped the top frame, so the new top frame is the parent
    TraversalFrame& parent = getStackTopFrame();
    parent.child_values[parent.n_assigned_child_values] = value;
    parent.n_assigned_child_values++;
}
