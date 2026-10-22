#include "solver/mccfr/parallel_mccfr.h"
#include "hand_data/hand.h"
#include "hand_data/stage.h"
#include "solver/hollow_node/hollow_round_node.h"
#include "utils.h"

#include <algorithm>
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
    shared_ptr<const CardsKeyRegistry> cards_key_registry,
    shared_ptr<IEquityMap> equity_map,
    optional<uint64_t> master_seed,
    size_t n_merge_groups
) :
    seed_maker_(master_seed),
    root_node_(std::move(root_node)),
    cfr_data_(std::move(cfr_data)),
    alive_players_idx_(ranges.size(), deadPlayersFromRanges(ranges)),
    preflop_hands_(JointHandRange(ranges, fixed_community_cards).getHandRangeData()),
    fixed_community_cards_(std::move(fixed_community_cards)),
    cards_key_registry_(std::move(cards_key_registry)),
    equity_map_(std::move(equity_map)),
    n_merge_groups_(n_merge_groups)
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
        cards_key_registry_,
        equity_map_,
        alive_players_idx_,
        max_total_n_actions_,
        action_rng_seed,
        card_sampler_seed,
        n_merge_groups_
    );
}

void ParallelHollowMCCFR::accumulateUpdateRecords(span<const UpdateRecord> records) {
    for (const UpdateRecord& record : records) {
        cfr_data_->accumulateUpdateRecord(record);
    }
}


size_t ParallelHollowMCCFR::reduceWorkersRecords(size_t n_workers) {
    size_t n_records = 0;
    for (size_t worker_idx = 0; worker_idx < n_workers; ++worker_idx) {
        span<const UpdateRecord> records = workers_[worker_idx].getUpdateRecords();
        accumulateUpdateRecords(records);
        n_records += records.size();
    }
    return n_records;
}

void ParallelHollowMCCFR::mergeUpdatesSerialForTest(size_t n_workers) {
    stats_.records_accumulated += reduceWorkersRecords(n_workers);
}

void ParallelHollowMCCFR::mergeUpdatesGroupedSerialForTest(size_t n_workers) {
    assert(n_merge_groups_ > 0);

    size_t n_records = 0;
    for (size_t group_idx = 0; group_idx < n_merge_groups_; ++group_idx) {
        n_records += mergeUpdatesGroup(group_idx, n_workers);
    }
    stats_.records_accumulated += n_records;
}

size_t ParallelHollowMCCFR::mergeUpdatesGroup(
    size_t group_idx, size_t n_workers
) {
    size_t n_records = 0;
    for (size_t worker_idx = 0; worker_idx < n_workers; ++worker_idx) {
        const vector<uint32_t>& merge_group_indices =
            workers_[worker_idx].mergeGroupRecordIndices()[group_idx];

        if (merge_group_indices.empty()) { continue; }

        span<const UpdateRecord> records = workers_[worker_idx].getUpdateRecords();
        for (uint32_t record_idx : merge_group_indices) {
            cfr_data_->accumulateUpdateRecord(records[record_idx]);
        }
        n_records += merge_group_indices.size();
    }
    return n_records;
}

void ParallelHollowMCCFR::run(
    size_t n_preflop_samples, size_t batch_size, bool parallel
) {
    if (n_preflop_samples == 0) {
        return;
    }

    logDealKeyCollisionDebug();

    remaining_ = n_preflop_samples;
    batch_size_ = max(size_t(1), batch_size);
    size_t n_requested_threads = parallel ? omp_get_max_threads() : 1;

    size_t n_preflop_hands = preflop_hands_.joint_hands.size();
    
    workers_.reserve(n_requested_threads);
    while (workers_.size() < n_requested_threads) {
        // initial seeds are not used: each worker is re-seeded before every deal
        workers_.push_back(makeWorker(0, 0));
    }

    vector<size_t> merge_counts_by_thread(n_requested_threads, 0);

    // NTIMING suppresses extra timing, main wall time is always measured 
    #ifndef NTIMING
    // busy time of the traversal in progress, written by each thread before the
    // post-traversal barrier and read by the master right after it
    vector<double> traversal_busy_time_by_thread(n_requested_threads, 0.0);
    stats_.traversal_busy_time_by_thread_s.assign(n_requested_threads, 0.0);
    double traversal_phase_start = 0.0;
    #endif

    double run_start_wtime = omp_get_wtime();

    #ifndef NTIMING
    // Boundary between a traversal phase and the reduction that follows it.
    // It is read the next cycle, after the first barrier.
    // Set it to the run start time to avoid an "if" check
    double traversal_phase_end = run_start_wtime;
    #endif

    // multiple omp threads are going to run the next block of code, even without explicit "for" loop
    #pragma omp parallel if (parallel) num_threads(n_requested_threads)
    {
        // these variables are local for each omp thread
        const size_t worker_idx = omp_get_thread_num();
        size_t thread_updated_records = 0;

        #pragma omp master
        {
            current_run_n_threads_ = omp_get_num_threads();
            stats_.n_run_threads = current_run_n_threads_;
        }

        while (true) {
            // initCycleState must stay before the barrier
            // Then after the barrier the whole team can use the values updated by initCycleState
            #pragma omp master
            { initCycleState(); }

            #pragma omp barrier

            #ifndef NTIMING
            // Must stay after the barrier: passing it is the proof that every
            // thread has finished reducing
            #pragma omp master
            {
                traversal_phase_start = omp_get_wtime();
                stats_.reduction_wall_time_s +=
                    traversal_phase_start - traversal_phase_end;
            }
            #endif

            // The final cycle's reduction is closed above, before the exit.
            if (done_) { break; }

            #ifndef NTIMING
            // exclude barrier waiting time
            double thread_traversal_busy_start = omp_get_wtime();
            #endif

            ParallelHollowMCCFRWorker& worker = workers_[worker_idx];
            worker.resetUpdateRecords();

            // cycle state is constant until the next barrier, read it once
            // improvaes mermory access
            size_t n_deals_this_cycle = n_deals_this_cycle_;
            size_t cycle_base_index = cycle_base_index_;

            // deal process time is unbalanced, use dynamic deal assignment
            // each worker claims the next unprocessed deal of the cycle
            while (true) {
                size_t cycle_deal_idx = cycle_deal_counter_.fetch_add(1, memory_order_relaxed);
                if (cycle_deal_idx >= n_deals_this_cycle) { break; }

                size_t current_training_idx = cycle_base_index + cycle_deal_idx;
                size_t current_preflop_idx = current_training_idx % n_preflop_hands;

                // the deal's RNG streams depend on the deal index only
                worker.reseed(
                    cycle_action_seeds_[cycle_deal_idx],
                    cycle_card_seeds_[cycle_deal_idx]
                );

                // main call to the worker for CFR traversal, accumulare update recordss
                const vector<Hand>& sampled_alive_hands =
                    preflop_hands_.joint_hands[current_preflop_idx];
                worker.runAllSeatsOneCardsSample(
                    sampled_alive_hands,
                    fixed_community_cards_
                );
            }

            #ifndef NTIMING
            // measure busy time before the barrier
            traversal_busy_time_by_thread[worker_idx] =
                omp_get_wtime() - thread_traversal_busy_start;
            #endif


            // ================================================================
            // Barrer between traversal and merge
            // ================================================================
            #pragma omp barrier

            #ifndef NTIMING
            #pragma omp master
            {
                // measure wall time after the barrier
                // the traversal_phase_end will be used by the next cycle
                // to measure reduction wall time
                traversal_phase_end = omp_get_wtime();
                stats_.traversal_phase_wall_time_s +=
                    traversal_phase_end - traversal_phase_start;

                // imbalance of this traversal: every thread waited for the slowest one
                double max_busy = 0.0;
                double sum_busy = 0.0;
                for (size_t thread_idx = 0; thread_idx < current_run_n_threads_; ++thread_idx) {
                    double busy = traversal_busy_time_by_thread[thread_idx];
                    max_busy = max(max_busy, busy);
                    sum_busy += busy;
                    stats_.traversal_busy_time_by_thread_s[thread_idx] += busy;
                }
                // accumulate total traversal time
                stats_.traversal_busy_time_s += sum_busy;
                // accumulate total wait time
                stats_.traversal_wait_slowest_time_s +=
                    current_run_n_threads_ * max_busy - sum_busy;
            }
            #endif

            if (n_merge_groups_ > 0) {  // parallel merge
                // dynamic beats static - group record counts are uneven
                #pragma omp for schedule(dynamic, 1) nowait
                for (size_t group_idx = 0; group_idx < n_merge_groups_; ++group_idx) {
                    thread_updated_records += mergeUpdatesGroup(
                        group_idx, current_run_n_threads_
                    );
                }
            } else {
                #pragma omp master // serial merge
                {
                    thread_updated_records += reduceWorkersRecords(current_run_n_threads_);
                }
            }

            // Closes the cycle whose traversal and reduction just completed. Must stay
            // master-only: the merge `omp for` is `nowait`, so some merge threads may still be running
            // Running finalizeCycleState is safe only because the merge path reads no cycle-loop state
            // Keep it that way
            #pragma omp master
            { finalizeCycleState(); }
        }

        merge_counts_by_thread[worker_idx] = thread_updated_records;
    }

    for (size_t n_records : merge_counts_by_thread) {
        stats_.records_accumulated += n_records;
    }
    stats_.run_wall_time_s += omp_get_wtime() - run_start_wtime;

    // Report every worker that exists, not just this run's team: workers_ only ever
    // grows, and pools built by a wider earlier run still hold their retained memory.
    stats_.worker_record_pool_stats.resize(workers_.size());
    for (size_t i = 0; i < workers_.size(); ++i) {
        stats_.worker_record_pool_stats[i] = workers_[i].getRecordPoolStats();
    }
}

void ParallelHollowMCCFR::initCycleState() {
    n_deals_per_cycle_ = batch_size_ * current_run_n_threads_;
    n_deals_this_cycle_ = min(remaining_, n_deals_per_cycle_);
    cycle_base_index_ = global_training_index_;
    done_ = (n_deals_this_cycle_ == 0);

    cycle_deal_counter_.store(0, memory_order_relaxed);

    cycle_action_seeds_.resize(n_deals_this_cycle_);
    cycle_card_seeds_.resize(n_deals_this_cycle_);
    for (size_t deal_idx = 0; deal_idx < n_deals_this_cycle_; ++deal_idx) {
        cycle_action_seeds_[deal_idx] = seed_maker_.uniform64();
        cycle_card_seeds_[deal_idx] = seed_maker_.uniform64();
    }
}

void ParallelHollowMCCFR::finalizeCycleState() {
    remaining_ -= n_deals_this_cycle_;
    global_training_index_ += n_deals_this_cycle_;
    stats_.deals_executed += n_deals_this_cycle_;
    ++stats_.cycles;
}

// ========================================================
// ParallelHollowMCCFRWorker
// ========================================================

ParallelHollowMCCFRWorker::ParallelHollowMCCFRWorker(
    const shared_ptr<HollowActionNode>& root_node,
    shared_ptr<const BucketedCFRData> cfr_data,
    const shared_ptr<const CardsKeyRegistry>& cards_key_registry,
    const shared_ptr<IEquityMap>& equity_map,
    const LivePlayersIdx& alive_players_idx,
    size_t max_total_n_actions,
    uint64_t action_rng_seed,
    uint64_t card_sampler_seed,
    size_t n_merge_groups
) :
    root_node_(root_node),
    cards_key_registry_(cards_key_registry),
    equity_map_(equity_map),
    alive_players_idx_(alive_players_idx),
    cfr_data_(std::move(cfr_data)),
    action_rng_(action_rng_seed),
    card_sampler_(card_sampler_seed),
    strategy_buffer_(max_total_n_actions, 0.0),
    child_values_buffer_(max_total_n_actions, 0.0),
    n_merge_groups_(n_merge_groups),
    merge_group_record_indices_(n_merge_groups),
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

void ParallelHollowMCCFRWorker::resetUpdateRecords() {
    // zero the counr, keep and re-fill the objects
    n_update_records_ = 0;
    // reset the merge group indices as well
    for (vector<uint32_t>& record_indices : merge_group_record_indices_) {
        record_indices.clear();
    }
}

UpdateRecordPoolStats ParallelHollowMCCFRWorker::getRecordPoolStats() const {
    return pool_stats_;
}

void ParallelHollowMCCFRWorker::trackRecordPoolGrowth(size_t old_capacity) {
    size_t new_capacity = update_records_.capacity();
    if (new_capacity > old_capacity) {
        ++pool_stats_.growth_events;
        pool_stats_.peak_record_capacity = new_capacity;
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

    // populate/overwrite (alive rank, stage) -> cards key id
    // eager, not lazy, because preflop to river keys are computed in one call
    span<const uint8_t> full_board = community_cards_;
    for (size_t alive_i = 0; alive_i < 2; ++alive_i) {
        cards_key_ids_by_player_[alive_i] = cards_key_registry_->getCardsKeyIds(
            seat_hands_[alive_i],
            full_board,
            player_seats_[alive_i],
            first_cards_key_stage_,
            last_cards_key_stage_
        );
    }
}

uint32_t ParallelHollowMCCFRWorker::cardsKeyIdForPlayerStage(
    int player_idx, Stage stage
) const {
    return cards_key_ids_by_player_[alive_players_idx_.aIdx(player_idx)][stage];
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

void ParallelHollowMCCFRWorker::reseed(uint64_t action_seed, uint64_t card_seed) {
    action_rng_ = rng::SplitMix64(action_seed);
    card_sampler_.seed(card_seed);
}

void ParallelHollowMCCFRWorker::runAllSeatsOneCardsSample(
    const vector<Hand>& sampled_alive_hands,
    const vector<uint8_t>& fixed_community_cards
) {
    resetWorkerForDeal(sampled_alive_hands, fixed_community_cards);

    for (size_t alive_i = 0; alive_i < 2; ++alive_i) {
        runCfrTraversal(player_seats_[alive_i]);
    }

    // n_update_records_ grows monotonically until the next per-sync reset, so the
    // max taken after each deal is the batch-wide occupancy high-water mark.
    pool_stats_.peak_record_count = max(pool_stats_.peak_record_count, n_update_records_);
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
    frame.action_key_id = ActionKeyRegistry::INVALID_ID;
    frame.cards_key_id = CardsKeyRegistry::INVALID_ID;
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
    frame.action_key_id = action_node->getActionKeyId();
    frame.cards_key_id = cardsKeyIdForPlayerStage(action_node->getCurrentPlayer(), stage);

    size_t n_actions = action_node->getChildren().size();
    allocateFrameChildData(frame, n_actions);
    span<const double> regret_values = cfr_data_->findRegretValues(
        frame.action_key_id, frame.cards_key_id
    );

    // with new pre-allocated infoset storage, regret_values are always present
    strategy_utils::normalizeStrategy(regret_values, frame.strategy);
    
    // if (regret_values.size() > 0) {
    //     strategy_utils::normalizeStrategy(regret_values, frame.strategy);
    // } else {
    //     // frame.strategy is already allocated
    //     // we need to assign a uniform strategy to it
    //     strategy_utils::assignUniformStrategy(frame.strategy);
    // }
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
    assert(frame.cards_key_id != CardsKeyRegistry::INVALID_ID);
    assert(frame.action_key_id != ActionKeyRegistry::INVALID_ID);
    size_t n_actions = frame.strategy.size();

    #ifndef NDEBUG
    DealUpdateKey debug_key{frame.action_key_id, frame.cards_key_id};
    auto [_, inserted] = deal_keys_debug_.insert(debug_key);
    assert(inserted);
    #endif

    UpdateRecord& record = getNextUpdateRecordEntry(
        frame.action_key_id, frame.cards_key_id, n_actions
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
        // frame.strategy is sigma^t - strategy at iteration t before the update
        record.update.cumulative_strategy_delta[i] = \
            frame.strategy[i] * cumstrat_weight;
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

    pushLastRecordMergeGroupIndex();

    popFrameAndPropagateValue();
}


void ParallelHollowMCCFRWorker::pushLastRecordMergeGroupIndex() {
    if (n_merge_groups_ != 0) {
        assert(n_update_records_ > 0);
        uint32_t record_idx = n_update_records_ - 1;
        const UpdateRecord& record = update_records_[record_idx];
        size_t group_idx = getMergeGroupIndex(record, n_merge_groups_);
        merge_group_record_indices_[group_idx].push_back(record_idx);
    }
}


UpdateRecord& ParallelHollowMCCFRWorker::getNextUpdateRecordEntry(
    uint32_t action_key_id, uint32_t cards_key_id, size_t n_actions
) {
    // increase the size of the update records stack if needed
    // bump n_update_records_, return the new un-filled record
    // the new update record - with cumulative_strategy_delta and regret_delta
    size_t next_record_idx = n_update_records_;
    ++n_update_records_;
    if (next_record_idx == update_records_.size()) {
        size_t old_capacity = update_records_.capacity();
        update_records_.emplace_back(action_key_id, cards_key_id, n_actions);
        trackRecordPoolGrowth(old_capacity);
        return update_records_.back();
    } else {
        UpdateRecord& slot = update_records_[next_record_idx];
        slot.action_key_id = action_key_id;
        slot.cards_key_id = cards_key_id;
        slot.update.resize(n_actions);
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
