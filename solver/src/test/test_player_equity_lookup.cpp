#include "community_cards.h"
#include "hand_data/pot.h"
#include "hand_data/stage.h"
#include "round_view/action_history.h"
#include "solver/hollow_node/hollow_round_node.h"
#include "solver/mccfr/bucketed_cfr_data.h"
#include "solver/mccfr/parallel_mccfr.h"
#include "solver/misc_utils/live_players_idx.h"
#include "solver/round_cards/cards_data_interface.h"
#include "solver/round_cards/player_equity_lookup.h"
#include "solver/straregy_key/action_key_registry.h"

#include <gtest/gtest.h>
#include <array>
#include <memory>
#include <span>
#include <unordered_map>
#include <vector>

using namespace std;
using namespace hollow_mccfr;

namespace {

Hand handFromCards(uint8_t c0, uint8_t c1) {
    return Hand(c0, c1);
}

struct FirstPlayerEquityCall {
    Hand first_hand;
    Hand second_hand;
    vector<uint8_t> board;
};

class CountingEquityMap : public IEquityMap {
public:
    mutable int first_player_calls = 0;
    mutable int vector_equity_calls = 0;
    mutable int scalar_equity_calls = 0;
    mutable Hand last_first_hand_{};
    mutable Hand last_second_hand_{};
    mutable vector<Hand> last_hands_copy_{};
    mutable vector<uint8_t> last_board_copy_{};
    mutable vector<FirstPlayerEquityCall> first_player_call_history_{};
    vector<double> vector_equities = {0.5, 0.3, 0.2};

    double getEquity(
        span<const Hand> hands,
        span<const uint8_t> community_cards,
        size_t player_index
    ) const override {
        ++scalar_equity_calls;
        last_hands_copy_.assign(hands.begin(), hands.end());
        last_board_copy_.assign(community_cards.begin(), community_cards.end());
        if (player_index >= vector_equities.size()) {
            throw logic_error("CountingEquityMap: unexpected scalar player index");
        }
        return vector_equities[player_index];
    }

    vector<double> getEquity(
        span<const Hand> hands,
        span<const uint8_t> community_cards
    ) const override {
        ++vector_equity_calls;
        last_hands_copy_.assign(hands.begin(), hands.end());
        last_board_copy_.assign(community_cards.begin(), community_cards.end());
        if (last_hands_copy_.size() != vector_equities.size()) {
            return vector<double>(last_hands_copy_.size(), 1.0 / last_hands_copy_.size());
        }
        return vector_equities;
    }

    double getEquityFirstPlayer(
        const Hand& first_player,
        const Hand& second_player,
        span<const uint8_t> community_cards
    ) const override {
        ++first_player_calls;
        last_first_hand_ = first_player;
        last_second_hand_ = second_player;
        last_board_copy_.assign(community_cards.begin(), community_cards.end());
        first_player_call_history_.push_back(
            FirstPlayerEquityCall{
                first_player,
                second_player,
                vector<uint8_t>(community_cards.begin(), community_cards.end())
            }
        );
        switch (community_cards.size()) {
            case 0: return 0.11;
            case 3: return 0.22;
            case 4: return 0.33;
            case 5: return 0.44;
            default:
                throw logic_error("CountingEquityMap: unexpected board size");
        }
    }
};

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

shared_ptr<HollowActionNode> makeFlopShowdownTree() {
    vector<Pot<double>> pots = {Pot<double>(vector<int>{0, 1}, 10.0)};
    vector<double> bets = {5.0, 5.0};
    auto terminal = make_shared<HollowTerminalNodeShowdown>(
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

}  // namespace

namespace hollow_mccfr {

struct ParallelHollowMCCFRWorkerEquityLookupTestAccess {
    static ParallelHollowMCCFRWorker makeWorker(
        const shared_ptr<HollowActionNode>& root_node,
        shared_ptr<const BucketedCFRData> cfr_data,
        const shared_ptr<const CardsKeyRegistry>& cards_key_registry,
        const shared_ptr<IEquityMap>& equity_map,
        const LivePlayersIdx& alive_players_idx,
        size_t max_total_n_actions,
        uint64_t action_rng_seed,
        uint64_t card_sampler_seed
    ) {
        return ParallelHollowMCCFRWorker(
            root_node,
            std::move(cfr_data),
            cards_key_registry,
            equity_map,
            alive_players_idx,
            max_total_n_actions,
            action_rng_seed,
            card_sampler_seed,
            0
        );
    }

    static void resetWorker(
        ParallelHollowMCCFRWorker& worker,
        const vector<Hand>& sampled_alive_hands,
        const vector<uint8_t>& fixed_community_cards
    ) {
        worker.resetWorkerForDeal(sampled_alive_hands, fixed_community_cards);
    }

    static const IPlayerEquityLookup& lookupForStage(
        ParallelHollowMCCFRWorker& worker,
        Stage stage
    ) {
        return worker.getPlayerEquityLookupForStage(stage);
    }

    static void runCfrTraversal(ParallelHollowMCCFRWorker& worker, int active_player_seat) {
        worker.runCfrTraversal(active_player_seat);
    }
};

}  // namespace hollow_mccfr

namespace {

// The stub cluster map yields the same key for every hand at a given stage,
// so a registry built from any heads-up ranges resolves every deal below.
shared_ptr<const CardsKeyRegistry> makeStubCardsKeyRegistry() {
    vector<optional<HandRange>> ranges(2);
    HandRange p0;
    p0.setWeight(0, 1, 1.0);
    HandRange p1;
    p1.setWeight(2, 3, 1.0);
    ranges[0] = std::move(p0);
    ranges[1] = std::move(p1);
    vector<uint8_t> fixed_flop = {10, 11, 12};
    return make_shared<const CardsKeyRegistry>(
        CardsKeyRegistry::buildRegistry(
            ranges, make_shared<StubCardsClusterKeyMap>(), fixed_flop
        )
    );
}

struct ParallelMccfrWorkerTestHarness {
    shared_ptr<const CardsKeyRegistry> cards_key_registry_ = makeStubCardsKeyRegistry();
    shared_ptr<IEquityMap> equity_map_ = make_shared<CountingEquityMap>();
    shared_ptr<HollowActionNode> root_node_ = makeFlopShowdownTree();
    shared_ptr<BucketedCFRData> cfr_data_ = make_shared<BucketedCFRData>(
        ActionKeyRegistry::traverseTreeAssignIds(*root_node_), *cards_key_registry_
    );
    LivePlayersIdx alive_players_idx_{2, vector<int>{}};
    ParallelHollowMCCFRWorker worker;

    ParallelMccfrWorkerTestHarness()
    : worker(
        ParallelHollowMCCFRWorkerEquityLookupTestAccess::makeWorker(
            root_node_,
            cfr_data_,
            cards_key_registry_,
            equity_map_,
            alive_players_idx_,
            1,
            123,
            456
        )
    ) {}

    CountingEquityMap& equityMap() {
        return static_cast<CountingEquityMap&>(*equity_map_);
    }
};

vector<Hand> makeSeatHands(initializer_list<pair<int, Hand>> seated_hands, size_t n_seats) {
    vector<Hand> hands(n_seats, EMPTY_HAND);
    for (const auto& [seat, hand] : seated_hands) {
        hands[seat] = hand;
    }
    return hands;
}

CommunityCards makeRiverBoard() {
    return CommunityCards(array<uint8_t, 5>{10, 11, 12, 13, 14});
}

pair<int, int> canonicalPotPair(span<const int> pot_player_seats) {
    return pot_player_seats[0] < pot_player_seats[1]
        ? make_pair(pot_player_seats[0], pot_player_seats[1])
        : make_pair(pot_player_seats[1], pot_player_seats[0]);
}

class FakeScalarEquityLookup : public IPlayerEquityLookup {
public:
    double getEquity(
        int equity_player_seat,
        span<const int> pot_player_seats
    ) const override {
        return values_.at({equity_player_seat, canonicalPotPair(pot_player_seats)});
    }

    void setEquity(int equity_player_seat, span<const int> pot_player_seats, double value) {
        values_[{equity_player_seat, canonicalPotPair(pot_player_seats)}] = value;
    }

private:
    struct Key {
        int equity_player_seat;
        pair<int, int> pot_pair;

        bool operator==(const Key& other) const = default;
    };

    struct KeyHash {
        size_t operator()(const Key& key) const {
            return (size_t(key.equity_player_seat) << 16)
                ^ (size_t(key.pot_pair.first) << 8)
                ^ size_t(key.pot_pair.second);
        }
    };

    unordered_map<Key, double, KeyHash> values_;
};

shared_ptr<HollowTerminalNodeShowdown> makeShowdownNode(
    Stage stage,
    const vector<Pot<double>>& pots,
    const vector<double>& bets
) {
    return make_shared<HollowTerminalNodeShowdown>(
        stage, pots, bets, nullptr
    );
}

}  // namespace

TEST(HeadsUpPlayerEquityLookupTest, ReturnsStoredEquityForFirstSeat) {
    HeadsUpPlayerEquityLookup lookup(1, 5, 0.7);
    EXPECT_DOUBLE_EQ(lookup.getEquity(1, vector<int>{1, 5}), 0.7);
}

TEST(HeadsUpPlayerEquityLookupTest, ReturnsComplementForSecondSeat) {
    HeadsUpPlayerEquityLookup lookup(1, 5, 0.7);
    EXPECT_DOUBLE_EQ(lookup.getEquity(5, vector<int>{5, 1}), 0.3);
}

TEST(HeadsUpPlayerEquityLookupTest, ReversedPotSeatOrderWorks) {
    HeadsUpPlayerEquityLookup lookup(0, 2, 0.4);
    EXPECT_DOUBLE_EQ(lookup.getEquity(0, vector<int>{2, 0}), 0.4);
    EXPECT_DOUBLE_EQ(lookup.getEquity(2, vector<int>{0, 2}), 0.6);
}

TEST(HeadsUpPlayerEquityLookupTest, ConstructorReordersSeatsAndComplementsEquity) {
    HeadsUpPlayerEquityLookup lookup(5, 1, 0.8);
    EXPECT_DOUBLE_EQ(lookup.getEquity(1, vector<int>{1, 5}), 0.2);
    EXPECT_DOUBLE_EQ(lookup.getEquity(5, vector<int>{5, 1}), 0.8);
}

TEST(HeadsUpPlayerEquityLookupTest, IsImmutableThroughConstReference) {
    const HeadsUpPlayerEquityLookup lookup(0, 1, 0.55);
    EXPECT_DOUBLE_EQ(lookup.getEquity(1, vector<int>{0, 1}), 0.45);
}

TEST(HeadsUpPlayerEquityLookupTest, RejectsMismatchedPotSeats) {
    HeadsUpPlayerEquityLookup lookup(1, 5, 0.7);
    EXPECT_THROW(lookup.getEquity(1, vector<int>{1, 2}), invalid_argument);
}

TEST(HeadsUpPlayerEquityLookupTest, RejectsInvalidPotSizesAndDuplicateSeats) {
    HeadsUpPlayerEquityLookup lookup(0, 1, 0.5);
    EXPECT_THROW(lookup.getEquity(0, vector<int>{0}), invalid_argument);
    EXPECT_THROW(lookup.getEquity(0, vector<int>{0, 0}), invalid_argument);
    EXPECT_THROW(lookup.getEquity(0, vector<int>{0, 1, 2}), invalid_argument);
}

TEST(HeadsUpPlayerEquityLookupTest, RejectsEquityPlayerOutsideStoredPair) {
    HeadsUpPlayerEquityLookup lookup(0, 1, 0.5);
    EXPECT_THROW(lookup.getEquity(2, vector<int>{0, 1}), invalid_argument);
}

TEST(HeadsUpPlayerEquityLookupTest, RejectsIdenticalSeatsAtConstruction) {
    EXPECT_THROW(HeadsUpPlayerEquityLookup(2, 2, 0.5), invalid_argument);
}

TEST(DefaultPlayerEquityLookupTest, UsesExactSuppliedBoardPrefix) {
    CountingEquityMap equity_map;
    vector<Hand> hands = makeSeatHands({{0, handFromCards(0, 1)}, {1, handFromCards(2, 3)}}, 2);
    array<uint8_t, 3> flop_board{10, 11, 12};

    unique_ptr<IPlayerEquityLookup> lookup =
        equity_map.makePlayerEquityLookup(hands, flop_board);

    EXPECT_DOUBLE_EQ(lookup->getEquity(0, vector<int>{0, 1}), 0.22);
    EXPECT_EQ(equity_map.first_player_calls, 1);
    EXPECT_EQ(equity_map.last_board_copy_.size(), 3);
}

TEST(DefaultPlayerEquityLookupTest, FactoryOwnsCopiesOfHandsAndBoardPrefix) {
    CountingEquityMap equity_map;
    vector<Hand> hands = makeSeatHands({{1, handFromCards(0, 1)}, {5, handFromCards(2, 3)}}, 6);
    array<uint8_t, 3> flop_board{10, 11, 12};

    unique_ptr<IPlayerEquityLookup> lookup =
        equity_map.makePlayerEquityLookup(hands, flop_board);

    hands[1] = EMPTY_HAND;
    hands[5] = EMPTY_HAND;
    fill(flop_board.begin(), flop_board.end(), uint8_t(0));

    vector<int> pot = {1, 5};
    EXPECT_NO_THROW(lookup->getEquity(1, pot));
    EXPECT_EQ(equity_map.first_player_calls, 1);
    EXPECT_EQ(equity_map.last_board_copy_.size(), 3);
}

TEST(DefaultPlayerEquityLookupTest, NonContiguousHeadsUpUsesAscendingSeatOrder) {
    CountingEquityMap equity_map;
    vector<Hand> hands = makeSeatHands({{1, handFromCards(0, 1)}, {5, handFromCards(2, 3)}}, 6);
    array<uint8_t, 3> flop_board{10, 11, 12};
    unique_ptr<IPlayerEquityLookup> lookup =
        equity_map.makePlayerEquityLookup(hands, flop_board);

    EXPECT_DOUBLE_EQ(lookup->getEquity(1, vector<int>{5, 1}), 0.22);
    EXPECT_DOUBLE_EQ(lookup->getEquity(5, vector<int>{1, 5}), 0.78);
    EXPECT_EQ(equity_map.first_player_calls, 2);
}

TEST(DefaultPlayerEquityLookupTest, MultiwayMapsResultsToCanonicalSeats) {
    CountingEquityMap equity_map;
    equity_map.vector_equities = {0.5, 0.3, 0.2};

    vector<Hand> hands = makeSeatHands({
        {0, handFromCards(0, 1)},
        {2, handFromCards(2, 3)},
        {4, handFromCards(4, 5)}
    }, 5);
    array<uint8_t, 5> river_board{10, 11, 12, 13, 14};
    unique_ptr<IPlayerEquityLookup> lookup =
        equity_map.makePlayerEquityLookup(hands, river_board);

    vector<int> pot = {4, 0, 2};
    EXPECT_DOUBLE_EQ(lookup->getEquity(0, pot), 0.5);
    EXPECT_DOUBLE_EQ(lookup->getEquity(2, pot), 0.3);
    EXPECT_DOUBLE_EQ(lookup->getEquity(4, pot), 0.2);
    EXPECT_EQ(equity_map.scalar_equity_calls, 3);
    ASSERT_EQ(equity_map.last_hands_copy_.size(), 3);
    EXPECT_EQ(equity_map.last_hands_copy_[0], hands[0]);
    EXPECT_EQ(equity_map.last_hands_copy_[1], hands[2]);
    EXPECT_EQ(equity_map.last_hands_copy_[2], hands[4]);
}

TEST(HollowTerminalNodePotEquityLookupTest, UsesStageFreeScalarLookupForPayouts) {
    vector<Pot<double>> pots = {
        Pot<double>(vector<int>{0, 2}, 10.0),
        Pot<double>(vector<int>{1, 2, 3}, 30.0)
    };
    vector<double> bets = {5.0, 10.0, 20.0, 10.0};
    auto node = makeShowdownNode(RIVER, pots, bets);

    FakeScalarEquityLookup lookup;
    lookup.setEquity(2, vector<int>{0, 2}, 0.25);
    lookup.setEquity(2, vector<int>{1, 2, 3}, 0.5);

    EXPECT_DOUBLE_EQ(node->getPlayerEV(2, lookup), -20.0 + 0.25 * 10.0 + 0.5 * 30.0);

    lookup.setEquity(0, vector<int>{0, 2}, 0.75);
    lookup.setEquity(2, vector<int>{0, 2}, 0.25);
    lookup.setEquity(1, vector<int>{1, 2, 3}, 0.2);
    lookup.setEquity(2, vector<int>{1, 2, 3}, 0.5);
    lookup.setEquity(3, vector<int>{1, 2, 3}, 0.3);

    vector<double> round_ev = node->getRoundEV(lookup);
    EXPECT_DOUBLE_EQ(round_ev[0], -5.0 + 0.75 * 10.0);
    EXPECT_DOUBLE_EQ(round_ev[1], -10.0 + 0.2 * 30.0);
    EXPECT_DOUBLE_EQ(round_ev[2], -20.0 + 0.25 * 10.0 + 0.5 * 30.0);
    EXPECT_DOUBLE_EQ(round_ev[3], -10.0 + 0.3 * 30.0);
}

TEST(ParallelHollowMCCFRWorkerEquityLookupTest, LazyStageLifecycle) {
    ParallelMccfrWorkerTestHarness harness;
    vector<Hand> deal_hands = {Hand(0, 1), Hand(2, 3)};
    vector<uint8_t> fixed_flop = {10, 11, 12};

    CountingEquityMap& equity_map = harness.equityMap();
    int calls = equity_map.first_player_calls;
    ParallelHollowMCCFRWorkerEquityLookupTestAccess::resetWorker(
        harness.worker, deal_hands, fixed_flop
    );
    EXPECT_EQ(equity_map.first_player_calls, calls);

    const IPlayerEquityLookup& flop_lookup =
        ParallelHollowMCCFRWorkerEquityLookupTestAccess::lookupForStage(harness.worker, FLOP);
    EXPECT_EQ(equity_map.first_player_calls, ++calls);
    EXPECT_EQ(equity_map.last_board_copy_.size(), 3u);
    EXPECT_EQ(equity_map.last_first_hand_, Hand(0, 1));
    EXPECT_EQ(equity_map.last_second_hand_, Hand(2, 3));
    EXPECT_DOUBLE_EQ(flop_lookup.getEquity(0, vector<int>{0, 1}), 0.22);

    (void)ParallelHollowMCCFRWorkerEquityLookupTestAccess::lookupForStage(harness.worker, FLOP);
    EXPECT_EQ(equity_map.first_player_calls, calls);

    ParallelHollowMCCFRWorkerEquityLookupTestAccess::runCfrTraversal(harness.worker, 0);
    ParallelHollowMCCFRWorkerEquityLookupTestAccess::runCfrTraversal(harness.worker, 1);
    EXPECT_EQ(equity_map.first_player_calls, calls);

    (void)ParallelHollowMCCFRWorkerEquityLookupTestAccess::lookupForStage(harness.worker, TURN);
    EXPECT_EQ(equity_map.first_player_calls, ++calls);
    EXPECT_EQ(equity_map.last_board_copy_.size(), 4u);

    (void)ParallelHollowMCCFRWorkerEquityLookupTestAccess::lookupForStage(harness.worker, TURN);
    EXPECT_EQ(equity_map.first_player_calls, calls);

    (void)ParallelHollowMCCFRWorkerEquityLookupTestAccess::lookupForStage(harness.worker, RIVER);
    EXPECT_EQ(equity_map.first_player_calls, ++calls);
    EXPECT_EQ(equity_map.last_board_copy_.size(), 5u);

    (void)ParallelHollowMCCFRWorkerEquityLookupTestAccess::lookupForStage(harness.worker, SHOWDOWN);
    EXPECT_EQ(equity_map.first_player_calls, calls);

    vector<Hand> next_deal_hands = {Hand(4, 5), Hand(6, 7)};
    vector<uint8_t> next_fixed_flop = {20, 21, 22};
    ParallelHollowMCCFRWorkerEquityLookupTestAccess::resetWorker(
        harness.worker, next_deal_hands, next_fixed_flop
    );
    EXPECT_EQ(equity_map.first_player_calls, calls);

    (void)ParallelHollowMCCFRWorkerEquityLookupTestAccess::lookupForStage(harness.worker, FLOP);
    EXPECT_EQ(equity_map.first_player_calls, ++calls);
    EXPECT_EQ(equity_map.last_first_hand_, Hand(4, 5));
    EXPECT_EQ(equity_map.last_second_hand_, Hand(6, 7));

    (void)ParallelHollowMCCFRWorkerEquityLookupTestAccess::lookupForStage(harness.worker, TURN);
    EXPECT_EQ(equity_map.first_player_calls, ++calls);
}
