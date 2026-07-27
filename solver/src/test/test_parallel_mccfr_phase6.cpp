#include "hand_data/card.h"
#include "hand_data/stage.h"
#include "round_view/action_history.h"
#include "solver/hollow_node/hollow_round_node.h"
#include "solver/mccfr/bucketed_cfr_data.h"
#include "solver/mccfr/parallel_mccfr.h"
#include "solver/round_cards/hand_range.h"

#include <gtest/gtest.h>
#include <array>
#include <memory>
#include <optional>
#include <span>
#include <vector>
#include <omp.h>

using namespace std;
using namespace hollow_mccfr;

namespace {

class StubCardsClusterKeyMap : public ICardsClusterKeyMap {
public:
    CardsClusterKey getClusterCardsKey(
        const Hand&,
        span<const uint8_t> community_cards
    ) const override {
        size_t n_clusters = community_cards.empty()
            ? 1
            : size_t(stageFromNCommunityCards(int(community_cards.size()))) + 1;
        vector<uint32_t> clusters(n_clusters, 1);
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
    auto terminal = make_shared<HollowTerminalNodePotEquity>(
        FLOP, pots, bets, nullptr
    );

    RoundActions history;
    vector<int> child_actions = {0};
    return make_shared<HollowActionNode>(
        PREFLOP,
        0,
        history,
        nullptr,
        child_actions,
        vector<shared_ptr<HollowRoundNode>>{terminal}
    );
}

vector<optional<HandRange>> makeHeadsUpRanges() {
    vector<optional<HandRange>> ranges(2);
    HandRange p0;
    p0.setWeight(Card::cardStringToIndex("Ah"), Card::cardStringToIndex("Kd"), 1.0);
    HandRange p1;
    p1.setWeight(Card::cardStringToIndex("Qs"), Card::cardStringToIndex("Jc"), 1.0);
    ranges[0] = move(p0);
    ranges[1] = move(p1);
    return ranges;
}

vector<uint8_t> flopCards() {
    return {
        Card::cardStringToIndex("As"),
        Card::cardStringToIndex("6h"),
        Card::cardStringToIndex("7c")
    };
}

ParallelHollowMCCFR makeSolver(uint64_t seed) {
    shared_ptr<HollowActionNode> root = makeFlopShowdownTree();
    auto cfr_data = make_shared<BucketedCFRData>(BucketedCFRData::forTree(*root));
    auto cluster_map = make_shared<StubCardsClusterKeyMap>();
    auto equity_map = make_shared<FixedEquityMap>();
    return ParallelHollowMCCFR(
        root,
        cfr_data,
        makeHeadsUpRanges(),
        flopCards(),
        cluster_map,
        equity_map,
        seed
    );
}

StrategyRegretMap<SKey> runAndSnapshot(ParallelHollowMCCFR& solver, size_t n_deals) {
    solver.run(n_deals, /*parallel=*/false);
    return ParallelHollowMCCFR::TestAccess::cfrData(solver).buildFlatRegretMap();
}

bool sameRegretMaps(
    const StrategyRegretMap<SKey>& left,
    const StrategyRegretMap<SKey>& right
) {
    if (left.size() != right.size()) {
        return false;
    }
    for (const auto& [key, regret] : left) {
        auto it = right.find(key);
        if (it == right.end()) {
            return false;
        }
        if (it->second.getRegretSum() != regret.getRegretSum()) {
            return false;
        }
        if (it->second.getCumulativeStrategy() != regret.getCumulativeStrategy()) {
            return false;
        }
    }
    return true;
}

UpdateRecord makeRecord(
    ActionId action_id,
    uint32_t cluster,
    span<const double> regret_delta,
    span<const double> strategy_delta
) {
    CardsClusterKey cards_key(span<const uint32_t>(&cluster, 1));
    UpdateRecord record(action_id, std::move(cards_key), regret_delta.size());
    copy(regret_delta.begin(), regret_delta.end(), record.update.regret_delta.begin());
    copy(strategy_delta.begin(), strategy_delta.end(),
         record.update.cumulative_strategy_delta.begin());
    return record;
}

}  // namespace

TEST(ParallelHollowMCCFRSchedulingTest, ExactDealCountsAndRunComposition) {
    ParallelHollowMCCFR solver = makeSolver(1234);
    const size_t thread_count = 1;

    auto runAndExpect = [&](size_t n_deals, size_t expected_cycles, size_t expected_partial) {
        ParallelHollowMCCFR::TestAccess::resetStats(solver);
        ParallelHollowMCCFR::TestAccess::globalTrainingIndex(solver) = 0;
        solver.setSamplesPerWorkerPerSync(1);
        solver.run(n_deals, /*parallel=*/false);
        const ParallelHollowMCCFR::Stats& stats = solver.stats();
        EXPECT_EQ(stats.deals_executed, n_deals);
        EXPECT_EQ(stats.target_traversals_executed, n_deals * 2);
        EXPECT_EQ(stats.cycles, expected_cycles);
        EXPECT_EQ(stats.partial_cycles, expected_partial);
    };

    runAndExpect(1, 1, 0);
    runAndExpect(thread_count, thread_count, 0);
    runAndExpect(thread_count + 1, thread_count + 1, 0);
    runAndExpect(2 * thread_count + 3, 2 * thread_count + 3, 0);

    ParallelHollowMCCFR::TestAccess::globalTrainingIndex(solver) = 0;
    StrategyRegretMap<SKey> once_state = runAndSnapshot(solver, 5);
    ParallelHollowMCCFR fresh = makeSolver(1234);
    StrategyRegretMap<SKey> replay_state = runAndSnapshot(fresh, 5);
    EXPECT_TRUE(sameRegretMaps(once_state, replay_state));

    ParallelHollowMCCFR split_solver = makeSolver(1234);
    ParallelHollowMCCFR::TestAccess::globalTrainingIndex(split_solver) = 0;
    split_solver.run(3, false);
    split_solver.run(2, false);
    StrategyRegretMap<SKey> split_state =
        ParallelHollowMCCFR::TestAccess::cfrData(split_solver).buildFlatRegretMap();
    EXPECT_TRUE(sameRegretMaps(split_state, once_state));
}

TEST(ParallelHollowMCCFRBatchingTest, WorkerRecordSpanCoversBatchDealsInOrder) {
    ParallelHollowMCCFR solver = makeSolver(77);
    solver.setSamplesPerWorkerPerSync(3);
    solver.run(3, /*parallel=*/false);

    const ParallelHollowMCCFRWorker& worker =
        ParallelHollowMCCFR::TestAccess::workers(solver)[0];
    span<const UpdateRecord> batch_span =
        ParallelHollowMCCFR::TestAccess::workerRecords(worker);
    ASSERT_EQ(
        ParallelHollowMCCFR::TestAccess::workerDealRecords(worker, 0).size()
            + ParallelHollowMCCFR::TestAccess::workerDealRecords(worker, 1).size()
            + ParallelHollowMCCFR::TestAccess::workerDealRecords(worker, 2).size(),
        batch_span.size()
    );

    size_t offset = 0;
    for (size_t deal_i = 0; deal_i < 3; ++deal_i) {
        span<const UpdateRecord> deal_records =
            ParallelHollowMCCFR::TestAccess::workerDealRecords(worker, deal_i);
        ASSERT_EQ(deal_records.data(), batch_span.data() + offset);
        offset += deal_records.size();
    }
    EXPECT_EQ(offset, batch_span.size());
}

TEST(ParallelHollowMCCFRTwoResetScopesTest, BatchRecordCountMatchesBatchOne) {
    ParallelHollowMCCFR batch_one = makeSolver(99);
    batch_one.setSamplesPerWorkerPerSync(1);
    batch_one.run(6, false);
    size_t records_batch_one = batch_one.stats().records_accumulated;

    ParallelHollowMCCFR batched = makeSolver(99);
    batched.setSamplesPerWorkerPerSync(3);
    batched.run(6, false);
    size_t records_batched = batched.stats().records_accumulated;

    EXPECT_EQ(records_batch_one, records_batched);
}

TEST(ParallelHollowMCCFRTwoResetScopesTest, DealResetPreservesPoolAppendOffsetInBatch) {
    ParallelHollowMCCFR solver = makeSolver(101);
    solver.setSamplesPerWorkerPerSync(2);
    solver.run(2, false);

    const ParallelHollowMCCFRWorker& worker =
        ParallelHollowMCCFR::TestAccess::workers(solver)[0];
    ASSERT_EQ(ParallelHollowMCCFR::TestAccess::workerDealRecords(worker, 0).size()
                  + ParallelHollowMCCFR::TestAccess::workerDealRecords(worker, 1).size(),
              ParallelHollowMCCFR::TestAccess::workerRecordCount(worker));
    EXPECT_GT(ParallelHollowMCCFR::TestAccess::workerDealRecords(worker, 1).size(), 0u);
    EXPECT_EQ(
        ParallelHollowMCCFR::TestAccess::workerDealRecords(worker, 1).data(),
        ParallelHollowMCCFR::TestAccess::workerRecords(worker).data()
            + ParallelHollowMCCFR::TestAccess::workerDealRecords(worker, 0).size()
    );
}

TEST(ParallelHollowMCCFRReductionTest, ShardedMatchesSerialForSameRecords) {
    array<double, 2> delta_a{1.0, -1.0};
    array<double, 2> strat_a{0.5, 0.5};
    array<double, 2> delta_b{-3.0, 0.0};
    array<double, 2> strat_b{0.0, 0.0};

    vector<UpdateRecord> records = {
        makeRecord(0, 10, delta_a, strat_a),
        makeRecord(0, 11, delta_a, strat_a),
        makeRecord(0, 10, delta_b, strat_b),
    };

    ParallelHollowMCCFR serial_solver = makeSolver(2);
    serial_solver.run(1, false);
    BucketedCFRData& serial_data = ParallelHollowMCCFR::TestAccess::cfrData(serial_solver);
    serial_data = BucketedCFRData(serial_data.registry());
    ParallelHollowMCCFR::TestAccess::loadWorkerRecords(
        ParallelHollowMCCFR::TestAccess::workers(serial_solver)[0],
        records
    );
    vector<span<const UpdateRecord>> worker_spans{
        ParallelHollowMCCFR::TestAccess::workerRecords(
            ParallelHollowMCCFR::TestAccess::workers(serial_solver)[0]
        )
    };
    ParallelHollowMCCFR::TestAccess::reduceDealOrder(serial_solver, 1, 1, worker_spans);
    StrategyRegretMap<SKey> serial_map =
        ParallelHollowMCCFR::TestAccess::cfrData(serial_solver).buildFlatRegretMap();

    ParallelHollowMCCFR sharded_solver = makeSolver(3);
    sharded_solver.run(1, false);
    BucketedCFRData& sharded_data = ParallelHollowMCCFR::TestAccess::cfrData(sharded_solver);
    sharded_data = BucketedCFRData(sharded_data.registry());
    auto& sharded_worker = ParallelHollowMCCFR::TestAccess::workers(sharded_solver)[0];
    ParallelHollowMCCFR::TestAccess::loadWorkerRecords(sharded_worker, records);
    ParallelHollowMCCFR::TestAccess::partitionWorkerRecordsByShard(sharded_worker, 4);
    worker_spans[0] = ParallelHollowMCCFR::TestAccess::workerRecords(sharded_worker);
    sharded_solver.setNReductionShards(4);
    ParallelHollowMCCFR::TestAccess::resetStats(sharded_solver);
    ParallelHollowMCCFR::TestAccess::reduceSharded(
        sharded_solver, 1, 1, worker_spans
    );

    StrategyRegretMap<SKey> sharded_map =
        ParallelHollowMCCFR::TestAccess::cfrData(sharded_solver).buildFlatRegretMap();
    EXPECT_TRUE(sameRegretMaps(serial_map, sharded_map));
}

TEST(ParallelHollowMCCFRReductionTest, SameKeyClampingOrderIsPreserved) {
    shared_ptr<HollowActionNode> root = makeFlopShowdownTree();
    BucketedCFRData data(BucketedCFRData::forTree(*root));

    array<double, 1> positive{2.0};
    array<double, 1> negative{-5.0};

    auto applyOrdered = [&](span<const double> first, span<const double> second) {
        BucketedCFRData local(BucketedCFRData::forTree(*root));
        local.accumulateUpdateRecord(makeRecord(0, 7, first, first));
        local.accumulateUpdateRecord(makeRecord(0, 7, second, second));
        return local.buildFlatRegretMap();
    };

    StrategyRegretMap<SKey> pos_then_neg = applyOrdered(positive, negative);
    StrategyRegretMap<SKey> neg_then_pos = applyOrdered(negative, positive);

    ASSERT_EQ(pos_then_neg.size(), 1u);
    ASSERT_EQ(neg_then_pos.size(), 1u);
    EXPECT_NE(
        pos_then_neg.begin()->second.getRegretSum(),
        neg_then_pos.begin()->second.getRegretSum()
    );
}

TEST(ParallelHollowMCCFRParallelSmokeTest, MultiThreadRunCompletes) {
    omp_set_num_threads(4);
    ParallelHollowMCCFR solver = makeSolver(42);
    solver.run(32, /*parallel=*/true);
    EXPECT_EQ(solver.stats().deals_executed, 32u);
    EXPECT_EQ(solver.stats().target_traversals_executed, 64u);
    EXPECT_GT(solver.stats().records_accumulated, 0u);
}
