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
}

void ParallelHollowMCCFR::run(size_t n_preflop_samples, bool parallel) {
    if (n_preflop_samples == 0) {
        return;
    }

    logDealKeyCollisionDebug();

    size_t n_preflops_per_worker_per_cycle = 1;
    size_t n_threads = parallel ? omp_get_max_threads() : 1;
    size_t n_preflops_per_cycle = n_preflops_per_worker_per_cycle * n_threads;

    size_t n_preflop_hands = preflop_hands_.joint_hands.size();

    workers_.reserve(n_threads);
    while (workers_.size() < n_threads) {
        workers_.emplace_back(
            root_node_,
            cfr_data_,
            cluster_cards_keys_map_,
            equity_map_,
            alive_players_idx_,
            max_total_n_actions_,
            seed_maker_.uniform64(),
            seed_maker_.uniform64()
        );
    }

    size_t remaining = n_preflop_samples;
    vector<span<const UpdateRecord>> updates_this_cycle(n_preflops_per_cycle);
    while (remaining > 0) {
        size_t n_preflops_this_cycle = min(remaining, n_preflops_per_cycle);
        updates_this_cycle.resize(n_preflops_this_cycle);

        auto traversal_compute_start = chrono::steady_clock::now();
        #pragma omp parallel for if (parallel) schedule(static, n_preflops_per_worker_per_cycle)
        for (
            size_t cycle_preflop_idx = 0;
            cycle_preflop_idx < n_preflops_this_cycle;
            cycle_preflop_idx++
        ) {
            size_t current_training_idx = global_training_index_ + cycle_preflop_idx;
            size_t current_preflop_idx = current_training_idx % n_preflop_hands;

            size_t thread_idx = omp_get_thread_num();
            ParallelHollowMCCFRWorker& worker = workers_[thread_idx];

            const vector<Hand>& sampled_alive_hands =
                preflop_hands_.joint_hands[current_preflop_idx];
            worker.runAllSeatsOneCardsSample(
                sampled_alive_hands,
                fixed_community_cards_
            );

            updates_this_cycle[cycle_preflop_idx] = worker.getUpdateRecords();
        }
        auto traversal_compute_end = chrono::steady_clock::now();
        stats_.traversal_compute_time_s +=
            chrono::duration<double>(traversal_compute_end - traversal_compute_start).count();

        auto accumulate_updates_start = chrono::steady_clock::now();
        for (span<const UpdateRecord> records : updates_this_cycle) {
            accumulateUpdateRecords(records);
        }
        auto accumulate_updates_end = chrono::steady_clock::now();
        stats_.updates_accumulation_time_s +=
            chrono::duration<double>(accumulate_updates_end - accumulate_updates_start).count();

        global_training_index_ += n_preflops_this_cycle;
        remaining -= n_preflops_this_cycle;
    }
}

void ParallelHollowMCCFR::accumulateUpdateRecords(
    span<const UpdateRecord> records
) {
    for (const UpdateRecord& record : records) {
        const StrategyDelta& update = record.update;
        int n_actions = int(update.regret_delta.size());

        auto [regret_data, inserted] = cfr_data_->tryEmplaceRegret(
            record.action_id, record.cards_key, n_actions
        );
        if (inserted) {
            ++stats_.strategy_entries_created;
        } else {
            ++stats_.strategy_entries_updated;
        }
        regret_data.accumulateRegretDelta(update.regret_delta);
        regret_data.accumulateStrategyDelta(update.cumulative_strategy_delta);
        ++stats_.records_accumulated;
    }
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

void ParallelHollowMCCFRWorker::resetWorker(
    const vector<Hand>& sampled_alive_hands,
    const vector<uint8_t>& fixed_community_cards
) {
    #ifndef NDEBUG
    deal_keys_debug_.clear();
    #endif

    // track the size of the update records vector
    // to avoid size reductions and data reallocations
    n_update_records_ = 0;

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
    resetWorker(sampled_alive_hands, fixed_community_cards);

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
        update_records_.emplace_back(action_id, std::move(cards_key), n_actions);
        return update_records_.back();
    } else {
        UpdateRecord& slot = update_records_[n_update_records_];
        slot.action_id = action_id;
        slot.cards_key = std::move(cards_key);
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
