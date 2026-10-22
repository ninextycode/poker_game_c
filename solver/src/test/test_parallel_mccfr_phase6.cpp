#include "hand_data/card.h"
#include "hand_data/stage.h"
#include "round_view/action_history.h"
#include "solver/hollow_node/hollow_round_node.h"
#include "solver/mccfr/bucketed_cfr_data.h"
#include "solver/mccfr/parallel_mccfr.h"
#include "solver/round_cards/hand_range.h"

#include "parallel_mccfr_test_access.h"

#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <memory>
#include <optional>
#include <span>
#include <vector>
#include <omp.h>

using namespace std;
using namespace hollow_mccfr;

namespace {

// Every distinct hand gets its own key at every stage, independent of the board,
// so the cards key registry holds one id per hand of the range for each stage.
class StubCardsClusterKeyMap : public ICardsClusterKeyMap {
public:
    CardsClusterKey getClusterCardsKey(
        const Hand& hand,
        span<const uint8_t> community_cards
    ) const override {
        size_t n_clusters = community_cards.empty()
            ? 1
            : size_t(stageFromNCommunityCards(int(community_cards.size()))) + 1;
        uint32_t hand_cluster = uint32_t(hand.data()[0]) * 52 + uint32_t(hand.data()[1]);
        vector<uint32_t> clusters(n_clusters, hand_cluster);
        return CardsClusterKey(clusters);
    }
};

class FixedEquityMap : public IEquityMap {
public:
    double getEquity(
        span<const Hand>, span<const uint8_t>, size_t player_index
    ) const override {
        return player_index == 0 ? 0.6 : 0.4;
    }

    vector<double> getEquity(span<const Hand>, span<const uint8_t>) const override {
        return {0.6, 0.4};
    }

    double getEquityFirstPlayer(
        const Hand&, const Hand&, span<const uint8_t>
    ) const override {
        return 0.6;
    }
};

shared_ptr<HollowActionNode> makeFlopShowdownTree() {
    vector<Pot<double>> pots = {Pot<double>(vector<int>{0, 1}, 10.0)};
    vector<double> bets = {5.0, 5.0};
    auto terminal = make_shared<HollowTerminalNodeShowdown>(
        FLOP, pots, bets, nullptr
    );

    RoundActions history;
    vector<int> child_actions = {0};
    // action nodes sit on the flop: the fixed board is a flop, so the cards key
    // registry has no preflop keys and a preflop acting node would have no slots
    return make_shared<HollowActionNode>(
        FLOP,
        0,
        history,
        nullptr,
        child_actions,
        vector<shared_ptr<HollowRoundNode>>{terminal}
    );
}

shared_ptr<HollowActionNode> makeMultiActionTree() {
    vector<Pot<double>> pots = {Pot<double>(vector<int>{0, 1}, 10.0)};
    vector<double> bets = {5.0, 5.0};
    auto terminal = make_shared<HollowTerminalNodeShowdown>(
        FLOP, pots, bets, nullptr
    );

    RoundActions base_history;
    base_history[PREFLOP] = {0};
    base_history[FLOP] = {0};

    auto make_child = [&](int flop_action) {
        RoundActions child_history = base_history;
        child_history[FLOP] = {flop_action};
        vector<int> child_actions = {0};
        return make_shared<HollowActionNode>(
            FLOP,
            0,
            child_history,
            nullptr,
            child_actions,
            vector<shared_ptr<HollowRoundNode>>{terminal}
        );
    };

    vector<shared_ptr<HollowRoundNode>> children = {
        make_child(100),
        make_child(200),
        make_child(300),
        make_child(400),
    };
    vector<int> child_actions(children.size(), 0);
    return make_shared<HollowActionNode>(
        FLOP,
        0,
        base_history,
        nullptr,
        child_actions,
        children
    );
}

// Four hands per player, so with the stub map every bucket has
// cards key ids 0..3 and the reduction tests can address distinct slots.
vector<optional<HandRange>> makeHeadsUpRanges() {
    vector<optional<HandRange>> ranges(2);
    HandRange p0;
    p0.setWeight(Card::cardStringToIndex("Ah"), Card::cardStringToIndex("Kd"), 1.0);
    p0.setWeight(Card::cardStringToIndex("Kh"), Card::cardStringToIndex("Qd"), 1.0);
    p0.setWeight(Card::cardStringToIndex("Qh"), Card::cardStringToIndex("Jd"), 1.0);
    p0.setWeight(Card::cardStringToIndex("Jh"), Card::cardStringToIndex("Td"), 1.0);
    HandRange p1;
    p1.setWeight(Card::cardStringToIndex("Qs"), Card::cardStringToIndex("Jc"), 1.0);
    p1.setWeight(Card::cardStringToIndex("Ts"), Card::cardStringToIndex("9c"), 1.0);
    p1.setWeight(Card::cardStringToIndex("9s"), Card::cardStringToIndex("8c"), 1.0);
    p1.setWeight(Card::cardStringToIndex("8s"), Card::cardStringToIndex("5c"), 1.0);
    ranges[0] = std::move(p0);
    ranges[1] = std::move(p1);
    return ranges;
}

vector<uint8_t> flopCards() {
    return {
        Card::cardStringToIndex("As"),
        Card::cardStringToIndex("6h"),
        Card::cardStringToIndex("7c")
    };
}

shared_ptr<const CardsKeyRegistry> makeStubCardsKeyRegistry(
    const vector<optional<HandRange>>& ranges
) {
    return make_shared<const CardsKeyRegistry>(
        CardsKeyRegistry::buildRegistry(
            ranges, make_shared<StubCardsClusterKeyMap>(), flopCards()
        )
    );
}

ParallelHollowMCCFR makeSolver(uint64_t seed, size_t n_merge_groups = 0) {
    shared_ptr<HollowActionNode> root = makeFlopShowdownTree();
    vector<optional<HandRange>> ranges = makeHeadsUpRanges();
    auto cards_key_registry = makeStubCardsKeyRegistry(ranges);
    auto cfr_data = make_shared<BucketedCFRData>(
        ActionKeyRegistry::traverseTreeAssignIds(*root), *cards_key_registry
    );
    auto equity_map = make_shared<FixedEquityMap>();
    return ParallelHollowMCCFR(
        root,
        cfr_data,
        ranges,
        flopCards(),
        cards_key_registry,
        equity_map,
        seed,
        n_merge_groups
    );
}

ParallelHollowMCCFR makeMultiActionSolver(uint64_t seed, size_t n_merge_groups = 0) {
    shared_ptr<HollowActionNode> root = makeMultiActionTree();
    vector<optional<HandRange>> ranges = makeHeadsUpRanges();
    auto cards_key_registry = makeStubCardsKeyRegistry(ranges);
    auto cfr_data = make_shared<BucketedCFRData>(
        ActionKeyRegistry::traverseTreeAssignIds(*root), *cards_key_registry
    );
    auto equity_map = make_shared<FixedEquityMap>();
    return ParallelHollowMCCFR(
        root,
        cfr_data,
        ranges,
        flopCards(),
        cards_key_registry,
        equity_map,
        seed,
        n_merge_groups
    );
}

BucketedCFRData runAndSnapshot(ParallelHollowMCCFR& solver, size_t n_deals) {
    solver.run(n_deals, 1, /*parallel=*/false);
    return ParallelHollowMCCFR::TestAccess::cfrData(solver);
}

bool sameSpan(span<const double> left, span<const double> right) {
    return equal(left.begin(), left.end(), right.begin(), right.end());
}

// Slot-by-slot comparison of two stores with the same layout.
// The reduction tests care about the stored numbers, not about the keys
// behind the ids, so no registry is needed here.
bool sameCfrData(const BucketedCFRData& left, const BucketedCFRData& right) {
    const vector<ActionBucket>& left_buckets = left.actionBuckets();
    const vector<ActionBucket>& right_buckets = right.actionBuckets();
    if (left_buckets.size() != right_buckets.size()) {
        return false;
    }
    for (size_t action_key_id = 0; action_key_id < left_buckets.size(); ++action_key_id) {
        const ActionBucket& lb = left_buckets[action_key_id];
        const ActionBucket& rb = right_buckets[action_key_id];
        if (lb.numCardsKeys() != rb.numCardsKeys()
            || lb.numActionOptions() != rb.numActionOptions()) {
            return false;
        }
        for (uint32_t cards_key_id = 0; cards_key_id < lb.numCardsKeys(); ++cards_key_id) {
            if (!sameSpan(lb.getRegretValues(cards_key_id), rb.getRegretValues(cards_key_id))) {
                return false;
            }
            if (!sameSpan(
                    lb.getCumStratNotNormValues(cards_key_id),
                    rb.getCumStratNotNormValues(cards_key_id)
                )) {
                return false;
            }
        }
    }
    return true;
}

UpdateRecord makeRecord(
    uint32_t action_key_id,
    uint32_t cards_key_id,
    span<const double> regret_delta,
    span<const double> strategy_delta
) {
    UpdateRecord record(action_key_id, cards_key_id, regret_delta.size());
    copy(regret_delta.begin(), regret_delta.end(), record.update.regret_delta.begin());
    copy(strategy_delta.begin(), strategy_delta.end(),
         record.update.cumulative_strategy_delta.begin());
    return record;
}

void configureOpenMpTeam(size_t n_threads) {
    omp_set_dynamic(0);
    omp_set_num_threads(n_threads);
}

}  // namespace

TEST(ParallelHollowMCCFRSchedulingTest, ExactDealCountsAndRunComposition) {
    ParallelHollowMCCFR solver = makeSolver(1234);
    const size_t thread_count = 1;

    auto runAndExpect = [&](
        size_t n_deals,
        size_t batch_size,
        size_t expected_cycles
    ) {
        ParallelHollowMCCFR::TestAccess::resetStats(solver);
        ParallelHollowMCCFR::TestAccess::globalTrainingIndex(solver) = 0;
        solver.run(n_deals, batch_size, /*parallel=*/false);
        const ParallelHollowMCCFR::Stats& stats = solver.stats();
        EXPECT_EQ(stats.deals_executed, n_deals);
        EXPECT_EQ(solver.targetTraversalsExecuted(), n_deals * 2);
        EXPECT_EQ(stats.cycles, expected_cycles);
    };

    runAndExpect(1, 1, 1);
    runAndExpect(thread_count, 1, thread_count);
    runAndExpect(thread_count + 1, 1, thread_count + 1);
    runAndExpect(2 * thread_count + 3, 1, 2 * thread_count + 3);

    runAndExpect(7, 3, 3);
    runAndExpect(6, 3, 2);
    runAndExpect(2, 3, 1);
    runAndExpect(1, 4, 1);
    runAndExpect(9, 4, 3);

    ParallelHollowMCCFR::TestAccess::globalTrainingIndex(solver) = 0;
    BucketedCFRData once_state = runAndSnapshot(solver, 5);
    ParallelHollowMCCFR fresh = makeSolver(1234);
    BucketedCFRData replay_state = runAndSnapshot(fresh, 5);
    EXPECT_TRUE(sameCfrData(once_state, replay_state));

    ParallelHollowMCCFR split_solver = makeSolver(1234);
    ParallelHollowMCCFR::TestAccess::globalTrainingIndex(split_solver) = 0;
    split_solver.run(3, 1, false);
    split_solver.run(2, 1, false);
    const BucketedCFRData& split_state = ParallelHollowMCCFR::TestAccess::cfrData(split_solver);
    EXPECT_TRUE(sameCfrData(split_state, once_state));
}

TEST(ParallelHollowMCCFRBatchingTest, WorkerRecordSpanCoversSynchronizationBatch) {
    ParallelHollowMCCFR solver = makeSolver(77);
    solver.run(3, 3, /*parallel=*/false);

    const ParallelHollowMCCFRWorker& worker =
        ParallelHollowMCCFR::TestAccess::workers(solver)[0];
    span<const UpdateRecord> batch_span =
        ParallelHollowMCCFR::TestAccess::workerRecords(worker);
    EXPECT_GT(batch_span.size(), 0u);
    EXPECT_EQ(batch_span.size(), ParallelHollowMCCFR::TestAccess::workerRecordCount(worker));
}

TEST(ParallelHollowMCCFRTwoResetScopesTest, BatchRecordCountMatchesBatchOne) {
    ParallelHollowMCCFR batch_one = makeSolver(99);
    batch_one.run(6, 1, false);
    size_t records_batch_one = batch_one.stats().records_accumulated;

    ParallelHollowMCCFR batched = makeSolver(99);
    batched.run(6, 3, false);
    size_t records_batched = batched.stats().records_accumulated;

    EXPECT_EQ(records_batch_one, records_batched);
}

TEST(ParallelHollowMCCFRTwoResetScopesTest, BatchAccumulatesRecordsAcrossDeals) {
    ParallelHollowMCCFR single_deal = makeSolver(101);
    single_deal.run(1, 1, false);
    size_t single_deal_records =
        ParallelHollowMCCFR::TestAccess::workerRecordCount(
            ParallelHollowMCCFR::TestAccess::workers(single_deal)[0]
        );

    ParallelHollowMCCFR batched = makeSolver(101);
    batched.run(2, 2, false);

    const ParallelHollowMCCFRWorker& worker =
        ParallelHollowMCCFR::TestAccess::workers(batched)[0];
    size_t batched_records = ParallelHollowMCCFR::TestAccess::workerRecordCount(worker);
    EXPECT_GT(batched_records, single_deal_records);
    EXPECT_EQ(
        batched_records,
        ParallelHollowMCCFR::TestAccess::workerRecords(worker).size()
    );
}

TEST(ParallelHollowMCCFRReductionTest, GroupedReductionMatchesSerialForSameRecords) {
    array<double, 2> delta_a{1.0, -1.0};
    array<double, 2> strat_a{0.5, 0.5};
    array<double, 2> delta_b{-3.0, 0.0};
    array<double, 2> strat_b{0.0, 0.0};

    vector<UpdateRecord> records = {
        makeRecord(0, 0, delta_a, strat_a),
        makeRecord(0, 1, delta_a, strat_a),
        makeRecord(0, 0, delta_b, strat_b),
    };

    ParallelHollowMCCFR serial_solver = makeSolver(2);
    serial_solver.run(1, 1, false);
    BucketedCFRData& serial_data = ParallelHollowMCCFR::TestAccess::cfrData(serial_solver);
    serial_data = serial_data.sameLayoutEmpty();
    ParallelHollowMCCFR::TestAccess::loadWorkerRecords(
        ParallelHollowMCCFR::TestAccess::workers(serial_solver)[0],
        records
    );
    ParallelHollowMCCFR::TestAccess::reduceDealOrder(serial_solver, 1);

    ParallelHollowMCCFR grouped_solver = makeSolver(3, 4);
    grouped_solver.run(1, 1, false);
    BucketedCFRData& grouped_data = ParallelHollowMCCFR::TestAccess::cfrData(grouped_solver);
    grouped_data = grouped_data.sameLayoutEmpty();
    auto& grouped_worker = ParallelHollowMCCFR::TestAccess::workers(grouped_solver)[0];
    ParallelHollowMCCFR::TestAccess::loadWorkerRecords(grouped_worker, records);
    ParallelHollowMCCFR::TestAccess::resetStats(grouped_solver);
    ParallelHollowMCCFR::TestAccess::reduceGrouped(grouped_solver, 1);

    EXPECT_TRUE(sameCfrData(
        ParallelHollowMCCFR::TestAccess::cfrData(serial_solver),
        ParallelHollowMCCFR::TestAccess::cfrData(grouped_solver)
    ));
}

TEST(ParallelHollowMCCFRReductionTest, SameKeyClampingOrderIsPreserved) {
    shared_ptr<HollowActionNode> root = makeFlopShowdownTree();
    ActionKeyRegistry action_key_registry = ActionKeyRegistry::traverseTreeAssignIds(*root);
    auto cards_key_registry = makeStubCardsKeyRegistry(makeHeadsUpRanges());

    array<double, 1> positive{2.0};
    array<double, 1> negative{-5.0};

    auto applyOrdered = [&](span<const double> first, span<const double> second) {
        BucketedCFRData local(action_key_registry, *cards_key_registry);
        local.accumulateUpdateRecord(makeRecord(0, 0, first, first));
        local.accumulateUpdateRecord(makeRecord(0, 0, second, second));
        span<const double> regret = local.findRegretValues(0, 0);
        return vector<double>(regret.begin(), regret.end());
    };

    vector<double> pos_then_neg = applyOrdered(positive, negative);
    vector<double> neg_then_pos = applyOrdered(negative, positive);

    ASSERT_EQ(pos_then_neg.size(), 1u);
    ASSERT_EQ(neg_then_pos.size(), 1u);
    // regret sums are floored at zero after every update, so the order matters:
    // +2 then -5 ends at 0, while -5 then +2 ends at 2
    EXPECT_NE(pos_then_neg, neg_then_pos);
}

TEST(ParallelHollowMCCFRParallelSmokeTest, MultiThreadRunCompletes) {
    configureOpenMpTeam(4);
    ParallelHollowMCCFR solver = makeSolver(42);
    solver.run(32, 1, /*parallel=*/true);
    EXPECT_EQ(solver.stats().deals_executed, 32u);
    EXPECT_EQ(solver.targetTraversalsExecuted(), 64u);
    EXPECT_GT(solver.stats().records_accumulated, 0u);
}

TEST(ParallelHollowMCCFRReductionTest, SerialAndGroupedStatsMatchForSameRecords) {
    array<double, 2> delta_a{1.0, -1.0};
    array<double, 2> strat_a{0.5, 0.5};
    array<double, 2> delta_b{-3.0, 0.0};
    array<double, 2> strat_b{0.0, 0.0};

    vector<UpdateRecord> records = {
        makeRecord(0, 0, delta_a, strat_a),
        makeRecord(0, 1, delta_a, strat_a),
        makeRecord(0, 0, delta_b, strat_b),
    };

    auto reduceLoadedRecords = [&](ParallelHollowMCCFR& solver, bool grouped) {
        ParallelHollowMCCFR::TestAccess::resetStats(solver);
        ParallelHollowMCCFR::TestAccess::loadWorkerRecords(
            ParallelHollowMCCFR::TestAccess::workers(solver)[0],
            records
        );
        if (grouped) {
            ParallelHollowMCCFR::TestAccess::reduceGrouped(solver, 1);
        } else {
            ParallelHollowMCCFR::TestAccess::reduceDealOrder(solver, 1);
        }
        return solver.stats();
    };

    ParallelHollowMCCFR serial_solver = makeSolver(10, 0);
    serial_solver.run(1, 1, false);
    ParallelHollowMCCFR::TestAccess::cfrData(serial_solver) =
        ParallelHollowMCCFR::TestAccess::cfrData(serial_solver).sameLayoutEmpty();
    ParallelHollowMCCFR::Stats serial_stats =
        reduceLoadedRecords(serial_solver, false);

    ParallelHollowMCCFR grouped_solver = makeSolver(11, 4);
    grouped_solver.run(1, 1, false);
    ParallelHollowMCCFR::TestAccess::cfrData(grouped_solver) =
        ParallelHollowMCCFR::TestAccess::cfrData(grouped_solver).sameLayoutEmpty();
    ParallelHollowMCCFR::Stats grouped_stats =
        reduceLoadedRecords(grouped_solver, true);

    EXPECT_EQ(serial_stats.records_accumulated, records.size());
    EXPECT_EQ(grouped_stats.records_accumulated, serial_stats.records_accumulated);
}

TEST(ParallelHollowMCCFRReductionTest, EveryRecordReducedExactlyOnce) {
    ParallelHollowMCCFR solver_one = makeSolver(12, 4);
    solver_one.run(1, 1, false);

    size_t records_per_deal = solver_one.stats().records_accumulated;
    ASSERT_GT(records_per_deal, 0u);

    // After the final cycle, the worker pool still holds that deal's records.
    size_t emitted_after_one =
        ParallelHollowMCCFR::TestAccess::workerRecordCount(
            ParallelHollowMCCFR::TestAccess::workers(solver_one)[0]
        );
    EXPECT_EQ(records_per_deal, emitted_after_one);

    // Multi-cycle runs reset the pool each cycle; stats must still reflect every deal.
    ParallelHollowMCCFR solver_many = makeSolver(12, 4);
    solver_many.run(3, 1, false);
    EXPECT_EQ(solver_many.stats().records_accumulated, 3 * records_per_deal);
}

TEST(ParallelHollowMCCFRReductionTest, EachActionBucketOwnedByOneMergeGroup) {
    array<double, 1> delta{1.0};
    vector<UpdateRecord> records = {
        makeRecord(0, 0, delta, delta),
        makeRecord(1, 0, delta, delta),
        makeRecord(2, 0, delta, delta),
        makeRecord(3, 0, delta, delta),
    };

    ParallelHollowMCCFR solver = makeSolver(13, 4);
    solver.run(1, 1, false);
    auto& worker = ParallelHollowMCCFR::TestAccess::workers(solver)[0];
    ParallelHollowMCCFR::TestAccess::loadWorkerRecords(worker, records);

    const size_t n_merge_groups = 4;
    const vector<vector<uint32_t>>& group_record_indices =
        ParallelHollowMCCFR::TestAccess::workerMergeGroupIndices(worker);

    EXPECT_EQ(
        ParallelHollowMCCFR::TestAccess::countPartitionedRecords(worker, n_merge_groups),
        records.size()
    );

    array<size_t, 4> action_owner_group = {n_merge_groups, n_merge_groups, n_merge_groups, n_merge_groups};
    for (size_t group_idx = 0; group_idx < n_merge_groups; ++group_idx) {
        for (uint32_t record_idx : group_record_indices[group_idx]) {
            uint32_t action_key_id = records[record_idx].action_key_id;
            ASSERT_LT(action_key_id, action_owner_group.size());
            if (action_owner_group[action_key_id] == n_merge_groups) {
                action_owner_group[action_key_id] = group_idx;
            } else {
                EXPECT_EQ(action_owner_group[action_key_id], group_idx);
            }
        }
    }
}

TEST(ParallelHollowMCCFRReductionTest, MergeGroupCountsAboveAndBelowThreadCount) {
    array<double, 1> delta{1.0};
    // makeFlopShowdownTree() registers a single action id (0); vary cards key ids instead.
    vector<UpdateRecord> records = {
        makeRecord(0, 0, delta, delta),
        makeRecord(0, 1, delta, delta),
        makeRecord(0, 2, delta, delta),
    };

    for (size_t n_merge_groups : {1u, 2u, 8u}) {
        ParallelHollowMCCFR solver = makeSolver(14, n_merge_groups);
        solver.run(1, 1, false);
        ParallelHollowMCCFR::TestAccess::cfrData(solver) =
            ParallelHollowMCCFR::TestAccess::cfrData(solver).sameLayoutEmpty();
        ParallelHollowMCCFR::TestAccess::loadWorkerRecords(
            ParallelHollowMCCFR::TestAccess::workers(solver)[0],
            records
        );
        ParallelHollowMCCFR::TestAccess::resetStats(solver);
        ParallelHollowMCCFR::TestAccess::reduceGrouped(solver, 1);
        EXPECT_EQ(solver.stats().records_accumulated, records.size());
    }
}

TEST(ParallelHollowMCCFRReductionTest, ZeroMergeGroupsUsesSerialFastPathCounts) {
    ParallelHollowMCCFR solver = makeSolver(15, 0);
    solver.run(4, 1, false);
    EXPECT_GT(solver.stats().records_accumulated, 0u);
    EXPECT_EQ(solver.stats().deals_executed, 4u);
}

TEST(ParallelHollowMCCFRBatchingTest, PartialFinalCyclePreservesDealCounts) {
    ParallelHollowMCCFR solver = makeSolver(16, 0);
    solver.run(6, 4, false);
    EXPECT_EQ(solver.stats().deals_executed, 6u);
    EXPECT_EQ(solver.targetTraversalsExecuted(), 12u);
    // 4 deals per cycle over 6 deals: one full cycle plus a short final one.
    EXPECT_EQ(solver.stats().cycles, 2u);
}

TEST(ParallelHollowMCCFRBatchingTest, WorkerCapacitiesStableAcrossRepeatedRuns) {
    ParallelHollowMCCFR solver = makeSolver(17, 0);
    solver.run(3, 1, false);
    size_t peak_capacity_batch_one = 0;
    for (const ParallelHollowMCCFRWorker& worker :
         ParallelHollowMCCFR::TestAccess::workers(solver)) {
        peak_capacity_batch_one = max(
            peak_capacity_batch_one,
            ParallelHollowMCCFR::TestAccess::workerRecordPoolStats(worker).peak_record_capacity
        );
    }

    ParallelHollowMCCFR grouped_solver = makeSolver(17, 8);
    grouped_solver.run(6, 4, false);
    for (const ParallelHollowMCCFRWorker& worker :
         ParallelHollowMCCFR::TestAccess::workers(grouped_solver)) {
        EXPECT_GE(
            ParallelHollowMCCFR::TestAccess::workerRecordPoolStats(worker).peak_record_capacity,
            peak_capacity_batch_one
        );
    }

    ParallelHollowMCCFR solver_after = makeSolver(17, 0);
    solver_after.run(2, 1, false);
    EXPECT_EQ(solver_after.stats().deals_executed, 2u);
}

TEST(ParallelHollowMCCFRReductionTest, Multiuint32_tMultiWorkerGroupedMatchesSerial) {
    constexpr size_t n_merge_groups = 4;
    constexpr size_t n_workers = 2;

    array<double, 1> delta_a{1.0};
    array<double, 1> delta_b{-0.5};

    vector<UpdateRecord> worker0_records = {
        makeRecord(0, 0, delta_a, delta_a),
        makeRecord(1, 1, delta_a, delta_a),
        makeRecord(0, 0, delta_b, delta_b),
    };
    vector<UpdateRecord> worker1_records = {
        makeRecord(2, 2, delta_a, delta_a),
        makeRecord(3, 3, delta_a, delta_a),
    };

    configureOpenMpTeam(n_workers);

    // in place: the solver is not movable (atomic deal counter)
    auto prepareSolver = [&](ParallelHollowMCCFR& solver) {
        solver.run(1, 1, /*parallel=*/true);
        ParallelHollowMCCFR::TestAccess::cfrData(solver) =
            ParallelHollowMCCFR::TestAccess::cfrData(solver).sameLayoutEmpty();
        ParallelHollowMCCFR::TestAccess::loadWorkerRecords(
            ParallelHollowMCCFR::TestAccess::workers(solver)[0],
            worker0_records
        );
        ParallelHollowMCCFR::TestAccess::loadWorkerRecords(
            ParallelHollowMCCFR::TestAccess::workers(solver)[1],
            worker1_records
        );
    };

    ParallelHollowMCCFR serial_solver = makeMultiActionSolver(100, 0);
    prepareSolver(serial_solver);
    ParallelHollowMCCFR::TestAccess::resetStats(serial_solver);
    ParallelHollowMCCFR::TestAccess::reduceDealOrder(serial_solver, n_workers);
    const ParallelHollowMCCFR::Stats& serial_stats = serial_solver.stats();

    ParallelHollowMCCFR grouped_solver = makeMultiActionSolver(101, n_merge_groups);
    prepareSolver(grouped_solver);
    ParallelHollowMCCFR::TestAccess::resetStats(grouped_solver);
    ParallelHollowMCCFR::TestAccess::reduceGrouped(grouped_solver, n_workers);
    const ParallelHollowMCCFR::Stats& grouped_stats = grouped_solver.stats();

    array<bool, 4> group_used{};
    for (size_t worker_idx = 0; worker_idx < 2; ++worker_idx) {
        const vector<vector<uint32_t>>& group_record_indices =
            ParallelHollowMCCFR::TestAccess::workerMergeGroupIndices(
                ParallelHollowMCCFR::TestAccess::workers(grouped_solver)[worker_idx]
            );
        for (size_t group_idx = 0; group_idx < n_merge_groups; ++group_idx) {
            if (!group_record_indices[group_idx].empty()) {
                group_used[group_idx] = true;
            }
        }
    }
    size_t groups_with_records = count(group_used.begin(), group_used.end(), true);
    EXPECT_GE(groups_with_records, 2u);

    EXPECT_TRUE(sameCfrData(
        ParallelHollowMCCFR::TestAccess::cfrData(serial_solver),
        ParallelHollowMCCFR::TestAccess::cfrData(grouped_solver)
    ));
    EXPECT_EQ(grouped_stats.records_accumulated, serial_stats.records_accumulated);
    EXPECT_EQ(
        grouped_stats.records_accumulated,
        worker0_records.size() + worker1_records.size()
    );
}

TEST(ParallelHollowMCCFRReductionTest, GroupedParallelRunBarrierOrderingSmoke) {
    configureOpenMpTeam(4);
    ParallelHollowMCCFR solver = makeSolver(21, 4);
    solver.run(32, 1, /*parallel=*/true);
    EXPECT_EQ(solver.stats().deals_executed, 32u);
    EXPECT_GT(solver.stats().records_accumulated, 0u);
    EXPECT_EQ(solver.stats().cycles, 8u);
    EXPECT_EQ(solver.stats().n_run_threads, 4u);
}

#ifndef NTIMING
TEST(ParallelHollowMCCFRTimingTest, RunWallTimeAndTeamSizeRecorded) {
    ParallelHollowMCCFR solver = makeSolver(123);
    solver.run(8, 1, /*parallel=*/false);
    const ParallelHollowMCCFR::Stats& stats = solver.stats();
    EXPECT_GT(stats.run_wall_time_s, 0.0);
    EXPECT_EQ(stats.n_run_threads, 1u);
    EXPECT_GT(stats.traversal_phase_wall_time_s, 0.0);
    EXPECT_GT(stats.reduction_wall_time_s, 0.0);
    EXPECT_GT(stats.traversal_busy_time_s, 0.0);
}

TEST(ParallelHollowMCCFRTimingTest, PhaseTimersNonNegativeAndBoundedByRunWall) {
    configureOpenMpTeam(4);
    ParallelHollowMCCFR solver = makeSolver(456);
    solver.run(16, 1, /*parallel=*/true);
    const ParallelHollowMCCFR::Stats& stats = solver.stats();
    EXPECT_GT(stats.run_wall_time_s, 0.0);
    EXPECT_EQ(stats.n_run_threads, 4u);
    EXPECT_GT(stats.traversal_phase_wall_time_s, 0.0);
    EXPECT_GT(stats.reduction_wall_time_s, 0.0);
    EXPECT_GT(stats.traversal_busy_time_s, 0.0);

    double phase_sum_s = stats.traversal_phase_wall_time_s + stats.reduction_wall_time_s;
    EXPECT_LE(phase_sum_s, stats.run_wall_time_s * 1.05);
    EXPECT_LE(
        stats.traversal_busy_time_s,
        stats.traversal_phase_wall_time_s * stats.n_run_threads * 1.05
    );
}
#endif