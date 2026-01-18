#include <gtest/gtest.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>
#include <vector>

#include "solver/action_id_as_chips_rules.h"
#include "round_view/round_view.h"

using namespace std;

namespace {

struct RoundViewConfig {
    Stage stage = PREFLOP;
    int big_blind = 100;
    int small_blind = 50;
    int to_call = 0;
    int already_bet = 0;
    int effective_stack = 1000;
    int min_raise_put_in = 0;
    int pot = 0;
    bool only_call_or_fold = false;
};

class RoundViewHarness {
public:
    RoundData data{};
    RoundView view;

    explicit RoundViewHarness(const RoundViewConfig& cfg)
        : view(data) {
        Init(cfg);
    }

private:
    void Init(const RoundViewConfig& cfg) {
        data.stage_ = cfg.stage;
        data.n_players_ = 2;
        data.n_players_not_folded_ = 2;
        data.small_blind_ = cfg.small_blind;
        data.big_blind_ = cfg.big_blind;

        data.small_blind_idx_ = 0;
        data.big_blind_idx_ = 1;
        data.current_player_idx_ = 0;
        data.end_player_idx_ = 1;
        data.last_possible_raiser_idx_ = -1;

        data.only_call_possible_ = cfg.only_call_or_fold;
        data.need_small_blind_ = false;
        data.need_big_blind_ = false;

        int initial_stack = cfg.effective_stack + cfg.already_bet;
        data.players_data_.init({initial_stack, initial_stack});
        data.players_data_.folded.assign(2, false);
        data.players_data_.allin.assign(2, false);

        data.current_round_player_bets_.assign(2, 0);
        data.prev_rounds_player_bets_.assign(2, 0);
        data.total_player_bets_.assign(2, 0);

        data.current_round_player_bets_[data.current_player_idx_] = cfg.already_bet;
        data.total_player_bets_[data.current_player_idx_] = cfg.already_bet;

        if (cfg.pot < cfg.already_bet) {
            throw invalid_argument("pot must be >= already_bet");
        }

        int other_idx = 1 - data.current_player_idx_;
        int other_bet = cfg.pot - cfg.already_bet;
        data.current_round_player_bets_[other_idx] = other_bet;
        data.total_player_bets_[other_idx] = other_bet;

        data.players_data_.stack[data.current_player_idx_] = initial_stack - cfg.already_bet;
        data.players_data_.stack[other_idx] = initial_stack - other_bet;

        data.effective_allin_total_bet_size_ = initial_stack;

        data.to_call_ = cfg.already_bet + cfg.to_call;
        if (cfg.min_raise_put_in == -1) {
            data.min_raise_to_ = -1;
        } else {
            data.min_raise_to_ = cfg.already_bet + cfg.min_raise_put_in;
        }

        data.winning_pots_.clear();
        data.hand_ranks_.assign(2, -1);
        data.community_cards_.clear();
        data.n_hands_dealt_ = 0;
    }
};

ActionIdAsChipsMapper::BetSizeRules MakeRules() {
    return ActionIdAsChipsMapper::BetSizeRules();
}

bool ContainsValue(const vector<int>& actions, int value) {
    return find(actions.begin(), actions.end(), value) != actions.end();
}

int CountValue(const vector<int>& actions, int value) {
    return static_cast<int>(count(actions.begin(), actions.end(), value));
}

void ExpectNoDuplicates(const vector<int>& actions) {
    vector<int> sorted = actions;
    sort(sorted.begin(), sorted.end());
    auto unique_end = unique(sorted.begin(), sorted.end());
    EXPECT_EQ(static_cast<size_t>(distance(sorted.begin(), unique_end)), actions.size());
}

int ComputeGeometricBetSize(Stage stage, int effective_stack, int pot, int to_call) {
    double n_streets = 0.0;
    if (stage == FLOP) {
        n_streets = 3.0;
    } else if (stage == TURN) {
        n_streets = 2.0;
    } else {
        throw invalid_argument("invalid stage for geometric bet size");
    }

    double stack = static_cast<double>(effective_stack - to_call);
    double pot_after_call = static_cast<double>(pot + to_call);
    double base = 1.0 + 2.0 * (stack / pot_after_call);
    double pot_fraction = (pow(base, 1.0 / n_streets) - 1.0) / 2.0;
    int extra = static_cast<int>(round(pot_fraction * pot_after_call));
    return extra + to_call;
}

void ExpectInvariants(const vector<int>& actions, const RoundView& view, bool check_order = true) {
    int to_call = view.getCurrentPlayerValueToCall();
    int effective_stack = view.getCurrentPlayerEffectiveStack();
    int call_action = min(to_call, effective_stack);
    bool fold_expected = to_call > 0;

    if (fold_expected) {
        EXPECT_TRUE(ContainsValue(actions, -1));
    } else {
        EXPECT_FALSE(ContainsValue(actions, -1));
    }

    EXPECT_TRUE(ContainsValue(actions, call_action));

    if (to_call >= effective_stack || view.onlyCallOrFold()) {
        vector<int> expected;
        if (fold_expected) {
            expected.push_back(-1);
        }
        expected.push_back(call_action);
        EXPECT_EQ(actions, expected);
    }

    for (int action : actions) {
        if (action == -1) {
            continue;
        }
        EXPECT_GE(action, 0);
        EXPECT_LE(action, effective_stack);
    }

    ExpectNoDuplicates(actions);

    if (check_order && !actions.empty()) {
        size_t idx = 0;
        if (fold_expected) {
            EXPECT_EQ(actions[0], -1);
            idx = 1;
        }
        if (idx < actions.size()) {
            EXPECT_EQ(actions[idx], call_action);
        }
    }
}

}  // namespace

// Smoke tests per street and mode.
TEST(ActionIdAsChipsMapperTest, Smoke_PreflopOpen_UsesBbSizes) {
    auto rules = MakeRules();
    rules.preflop_bet_sizes_bb = {2.0, 2.5, 3.0};
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;

    RoundViewConfig cfg;
    cfg.stage = PREFLOP;
    cfg.big_blind = 1000;
    cfg.small_blind = 500;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 100000;
    cfg.min_raise_put_in = 1000;
    cfg.pot = 0;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    vector<int> expected = {0, 100000, 2000, 2500, 3000};
    EXPECT_EQ(actions, expected);
    EXPECT_FALSE(ContainsValue(actions, 1000));
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperTest, Smoke_PreflopOpen_AlreadyBetAdjustsPutIn) {
    auto rules = MakeRules();
    rules.preflop_bet_sizes_bb = {2.0, 2.5, 3.0};
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;

    RoundViewConfig cfg;
    cfg.stage = PREFLOP;
    cfg.big_blind = 1000;
    cfg.small_blind = 500;
    cfg.to_call = 500;
    cfg.already_bet = 500;
    cfg.effective_stack = 100000;
    cfg.min_raise_put_in = 1500;
    cfg.pot = 1500;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    vector<int> expected = {-1, 500, 100000, 1500, 2000, 2500};
    EXPECT_EQ(actions, expected);
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperTest, Smoke_PreflopRaiseNode_UsesRaiseMultipliers) {
    auto rules = MakeRules();
    rules.preflop_raise_size_p_bet = {2.0, 3.0};
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;

    RoundViewConfig cfg;
    cfg.stage = PREFLOP;
    cfg.big_blind = 1000;
    cfg.small_blind = 500;
    cfg.to_call = 2000;
    cfg.already_bet = 1000;
    cfg.effective_stack = 50000;
    cfg.min_raise_put_in = 4000;
    cfg.pot = 3000;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    vector<int> expected = {-1, 2000, 50000, 5000, 8000};
    EXPECT_EQ(actions, expected);
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperTest, Smoke_FlopBetNode_UsesPotFractions) {
    auto rules = MakeRules();
    rules.flop_bet_sizes_p_pot = {0.33, 0.75, 1.0};
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;

    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 10000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 80000;
    cfg.min_raise_put_in = 2000;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    vector<int> expected = {0, 80000, 3300, 7500, 10000};
    EXPECT_EQ(actions, expected);
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperTest, Smoke_TurnBetNode_UsesPotFractions) {
    auto rules = MakeRules();
    rules.turn_bet_sizes_p_pot = {0.33, 0.75, 1.0};
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;

    RoundViewConfig cfg;
    cfg.stage = TURN;
    cfg.pot = 10000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 80000;
    cfg.min_raise_put_in = 2000;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    vector<int> expected = {0, 80000, 3300, 7500, 10000};
    EXPECT_EQ(actions, expected);
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperTest, Smoke_RiverBetNode_UsesPotFractions) {
    auto rules = MakeRules();
    rules.river_bet_sizes_p_pot = {0.33, 0.75, 1.0};
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;

    RoundViewConfig cfg;
    cfg.stage = RIVER;
    cfg.pot = 10000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 80000;
    cfg.min_raise_put_in = 2000;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    vector<int> expected = {0, 80000, 3300, 7500, 10000};
    EXPECT_EQ(actions, expected);
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperTest, Smoke_TurnRaiseNode_UsesRaiseMultipliers) {
    auto rules = MakeRules();
    rules.turn_raise_size_p_bet = {2.0, 2.5};
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;

    RoundViewConfig cfg;
    cfg.stage = TURN;
    cfg.pot = 20000;
    cfg.to_call = 6000;
    cfg.already_bet = 4000;
    cfg.effective_stack = 90000;
    cfg.min_raise_put_in = 12000;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    vector<int> expected = {-1, 6000, 90000, 16000, 21000};
    EXPECT_EQ(actions, expected);
    ExpectInvariants(actions, harness.view);
}

// Vector length and sorting tests.
TEST(ActionIdAsChipsMapperTest, VectorLength_EmptyPreflopBetSizes_StillHasCoreActions) {
    auto rules = MakeRules();
    rules.preflop_bet_sizes_bb.clear();
    rules.add_min_raise = false;

    RoundViewConfig cfg;
    cfg.stage = PREFLOP;
    cfg.big_blind = 1000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 20000;
    cfg.min_raise_put_in = 1000;
    cfg.pot = 0;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    vector<int> expected = {0, 20000};
    EXPECT_EQ(actions, expected);
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperTest, VectorLength_EmptyPreflopRaiseSizes_StillHasCoreActions) {
    auto rules = MakeRules();
    rules.preflop_raise_size_p_bet.clear();
    rules.add_min_raise = false;

    RoundViewConfig cfg;
    cfg.stage = PREFLOP;
    cfg.big_blind = 1000;
    cfg.to_call = 2000;
    cfg.already_bet = 1000;
    cfg.effective_stack = 20000;
    cfg.min_raise_put_in = 4000;
    cfg.pot = 3000;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    vector<int> expected = {-1, 2000, 20000};
    EXPECT_EQ(actions, expected);
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperTest, VectorLength_EmptyPostflopBetSizes_StillHasCoreActions) {
    auto rules = MakeRules();
    rules.flop_bet_sizes_p_pot.clear();
    rules.add_min_raise = false;

    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 10000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 20000;
    cfg.min_raise_put_in = 1000;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    vector<int> expected = {0, 20000};
    EXPECT_EQ(actions, expected);
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperTest, VectorLength_EmptyTurnBetSizes_StillHasCoreActions) {
    auto rules = MakeRules();
    rules.turn_bet_sizes_p_pot.clear();
    rules.add_min_raise = false;

    RoundViewConfig cfg;
    cfg.stage = TURN;
    cfg.pot = 10000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 20000;
    cfg.min_raise_put_in = 1000;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    vector<int> expected = {0, 20000};
    EXPECT_EQ(actions, expected);
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperTest, VectorLength_EmptyRiverBetSizes_StillHasCoreActions) {
    auto rules = MakeRules();
    rules.river_bet_sizes_p_pot.clear();
    rules.add_min_raise = false;

    RoundViewConfig cfg;
    cfg.stage = RIVER;
    cfg.pot = 10000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 20000;
    cfg.min_raise_put_in = 1000;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    vector<int> expected = {0, 20000};
    EXPECT_EQ(actions, expected);
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperTest, VectorLength_EmptyPostflopRaiseSizes_StillHasCoreActions) {
    auto rules = MakeRules();
    rules.flop_raise_size_p_bet.clear();
    rules.add_min_raise = false;

    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 10000;
    cfg.to_call = 5000;
    cfg.already_bet = 0;
    cfg.effective_stack = 20000;
    cfg.min_raise_put_in = 8000;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    vector<int> expected = {-1, 5000, 20000};
    EXPECT_EQ(actions, expected);
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperTest, VectorLength_EmptyTurnRaiseSizes_StillHasCoreActions) {
    auto rules = MakeRules();
    rules.turn_raise_size_p_bet.clear();
    rules.add_min_raise = false;

    RoundViewConfig cfg;
    cfg.stage = TURN;
    cfg.pot = 10000;
    cfg.to_call = 5000;
    cfg.already_bet = 0;
    cfg.effective_stack = 20000;
    cfg.min_raise_put_in = 8000;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    vector<int> expected = {-1, 5000, 20000};
    EXPECT_EQ(actions, expected);
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperTest, VectorLength_EmptyRiverRaiseSizes_StillHasCoreActions) {
    auto rules = MakeRules();
    rules.river_raise_size_p_bet.clear();
    rules.add_min_raise = false;

    RoundViewConfig cfg;
    cfg.stage = RIVER;
    cfg.pot = 10000;
    cfg.to_call = 5000;
    cfg.already_bet = 0;
    cfg.effective_stack = 20000;
    cfg.min_raise_put_in = 8000;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    vector<int> expected = {-1, 5000, 20000};
    EXPECT_EQ(actions, expected);
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperTest, VectorLength_SingleSize_PreflopBet) {
    auto rules = MakeRules();
    rules.preflop_bet_sizes_bb = {2.0};
    rules.add_min_raise = false;

    RoundViewConfig cfg;
    cfg.stage = PREFLOP;
    cfg.big_blind = 1000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 50000;
    cfg.min_raise_put_in = 1000;
    cfg.pot = 0;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    EXPECT_TRUE(ContainsValue(actions, 2000));
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperTest, VectorLength_SingleSize_PostflopRaise) {
    auto rules = MakeRules();
    rules.flop_raise_size_p_bet = {2.0};
    rules.add_min_raise = false;

    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 10000;
    cfg.to_call = 4000;
    cfg.already_bet = 0;
    cfg.effective_stack = 50000;
    cfg.min_raise_put_in = 6000;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    EXPECT_TRUE(ContainsValue(actions, 8000));
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperTest, VectorLength_LongVector_NoDuplicates) {
    auto rules = MakeRules();
    vector<double> sizes;
    for (int i = 1; i <= 40; ++i) {
        sizes.push_back(0.1 * i);
    }
    rules.flop_bet_sizes_p_pot = sizes;
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;

    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 10000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 100000;
    cfg.min_raise_put_in = 100;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    size_t expected_size = 2 + sizes.size();
    EXPECT_EQ(actions.size(), expected_size);
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperTest, VectorLength_UnsortedInput_MatchesSortedRun) {
    auto rules_unsorted = MakeRules();
    rules_unsorted.preflop_bet_sizes_bb = {3.0, 2.0, 2.5};
    rules_unsorted.add_min_raise = false;

    auto rules_sorted = MakeRules();
    rules_sorted.preflop_bet_sizes_bb = {2.0, 2.5, 3.0};
    rules_sorted.add_min_raise = false;

    RoundViewConfig cfg;
    cfg.stage = PREFLOP;
    cfg.big_blind = 1000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 50000;
    cfg.min_raise_put_in = 1000;
    cfg.pot = 0;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper_unsorted(rules_unsorted);
    ActionIdAsChipsMapper mapper_sorted(rules_sorted);
    auto actions_unsorted = mapper_unsorted.getLegalActions(harness.view);
    auto actions_sorted = mapper_sorted.getLegalActions(harness.view);

    EXPECT_EQ(actions_unsorted, actions_sorted);
    ExpectInvariants(actions_unsorted, harness.view);
}

// Min-raise behavior tests.
TEST(ActionIdAsChipsMapperTest, MinRaise_AddMinRaiseTrue_IncludesOnce) {
    auto rules = MakeRules();
    rules.flop_bet_sizes_p_pot = {0.1, 0.3, 1.0};
    rules.add_min_raise = true;
    rules.min_spr_for_allin = 0.0;

    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 10000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 50000;
    cfg.min_raise_put_in = 2000;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    EXPECT_EQ(CountValue(actions, 2000), 1);
    EXPECT_FALSE(ContainsValue(actions, 1000));
    EXPECT_TRUE(ContainsValue(actions, 3000));
    EXPECT_TRUE(ContainsValue(actions, 10000));
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperTest, MinRaise_AddMinRaiseFalse_InsertsOnFirstBelow) {
    auto rules = MakeRules();
    rules.preflop_raise_size_p_bet = {1.2, 2.0};
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;

    RoundViewConfig cfg;
    cfg.stage = PREFLOP;
    cfg.big_blind = 1000;
    cfg.to_call = 2000;
    cfg.already_bet = 0;
    cfg.effective_stack = 50000;
    cfg.min_raise_put_in = 3000;
    cfg.pot = 2000;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    vector<int> expected = {-1, 2000, 50000, 3000, 4000};
    EXPECT_EQ(actions, expected);
    EXPECT_EQ(CountValue(actions, 3000), 1);
    EXPECT_FALSE(ContainsValue(actions, 2400));
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperTest, MinRaise_IsAllIn_EarlyReturn) {
    auto rules = MakeRules();
    rules.preflop_bet_sizes_bb = {2.0};
    rules.add_min_raise = true;

    RoundViewConfig cfg;
    cfg.stage = PREFLOP;
    cfg.big_blind = 1000;
    cfg.to_call = 1000;
    cfg.already_bet = 0;
    cfg.effective_stack = 3000;
    cfg.min_raise_put_in = 3000;
    cfg.pot = 1000;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    vector<int> expected = {-1, 1000, 3000};
    EXPECT_EQ(actions, expected);
    ExpectInvariants(actions, harness.view);
}

// min_raise == -1 behavior tests.
TEST(ActionIdAsChipsMapperTest, MinRaiseMinusOne_Preflop_NoRaise_BetMode) {
    auto rules = MakeRules();
    rules.preflop_bet_sizes_bb = {2.0, 3.0};

    bool add_min_raise_values[] = {false, true};
    for (bool add_min_raise : add_min_raise_values) {
        rules.add_min_raise = add_min_raise;

        RoundViewConfig cfg;
        cfg.stage = PREFLOP;
        cfg.big_blind = 1000;
        cfg.to_call = 1000;
        cfg.already_bet = 0;
        cfg.effective_stack = 50000;
        cfg.min_raise_put_in = -1;
        cfg.pot = 1000;
        cfg.only_call_or_fold = false;

        RoundViewHarness harness(cfg);
        ActionIdAsChipsMapper mapper(rules);
        auto actions = mapper.getLegalActions(harness.view);

        vector<int> expected = {-1, 1000};
        EXPECT_EQ(actions, expected);
        EXPECT_FALSE(ContainsValue(actions, 50000));
        ExpectInvariants(actions, harness.view);
    }
}

TEST(ActionIdAsChipsMapperTest, MinRaiseMinusOne_Preflop_NoRaise_RaiseMode) {
    auto rules = MakeRules();
    rules.preflop_raise_size_p_bet = {2.0, 3.0};

    bool add_min_raise_values[] = {false, true};
    for (bool add_min_raise : add_min_raise_values) {
        rules.add_min_raise = add_min_raise;

        RoundViewConfig cfg;
        cfg.stage = PREFLOP;
        cfg.big_blind = 1000;
        cfg.to_call = 1000;
        cfg.already_bet = 500;
        cfg.effective_stack = 50000;
        cfg.min_raise_put_in = -1;
        cfg.pot = 1500;
        cfg.only_call_or_fold = false;

        RoundViewHarness harness(cfg);
        ActionIdAsChipsMapper mapper(rules);
        auto actions = mapper.getLegalActions(harness.view);

        vector<int> expected = {-1, 1000};
        EXPECT_EQ(actions, expected);
        EXPECT_FALSE(ContainsValue(actions, 50000));
        ExpectInvariants(actions, harness.view);
    }
}

TEST(ActionIdAsChipsMapperTest, MinRaiseMinusOne_Postflop_CheckOnly) {
    auto rules = MakeRules();
    rules.flop_bet_sizes_p_pot = {0.5};
    rules.add_min_raise = true;

    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 10000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 50000;
    cfg.min_raise_put_in = -1;
    cfg.only_call_or_fold = false;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    vector<int> expected = {0};
    EXPECT_EQ(actions, expected);
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperTest, MinRaiseMinusOne_AddMinRaiseTrue_NoFoldCollision) {
    auto rules = MakeRules();
    rules.preflop_bet_sizes_bb = {2.0};
    rules.add_min_raise = true;

    RoundViewConfig cfg;
    cfg.stage = PREFLOP;
    cfg.big_blind = 1000;
    cfg.to_call = 1000;
    cfg.already_bet = 0;
    cfg.effective_stack = 50000;
    cfg.min_raise_put_in = -1;
    cfg.pot = 1000;
    cfg.only_call_or_fold = false;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    EXPECT_EQ(CountValue(actions, -1), 1);
    vector<int> expected = {-1, 1000};
    EXPECT_EQ(actions, expected);
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperTest, OnlyCallOrFold_ReturnsOnlyFoldCall) {
    auto rules = MakeRules();
    rules.flop_bet_sizes_p_pot = {0.5};
    rules.add_min_raise = true;

    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 10000;
    cfg.to_call = 2000;
    cfg.already_bet = 0;
    cfg.effective_stack = 50000;
    cfg.min_raise_put_in = 3000;
    cfg.only_call_or_fold = true;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    vector<int> expected = {-1, 2000};
    EXPECT_EQ(actions, expected);
    ExpectInvariants(actions, harness.view);
}

// SPR heuristic tests.
TEST(ActionIdAsChipsMapperTest, SprHeuristic_Disabled_DoesNotBreakEarly) {
    auto rules = MakeRules();
    rules.flop_bet_sizes_p_pot = {0.5, 1.0, 1.5};
    rules.min_spr_for_allin = 0.0;
    rules.add_min_raise = false;

    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 20000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 50000;
    cfg.min_raise_put_in = 100;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    vector<int> expected = {0, 50000, 10000, 20000, 30000};
    EXPECT_EQ(actions, expected);
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperTest, SprHeuristic_ThresholdBreaksAtExpectedPoint) {
    auto rules = MakeRules();
    rules.flop_bet_sizes_p_pot = {0.5, 1.0, 2.0, 4.0};
    rules.min_spr_for_allin = 0.5;
    rules.add_min_raise = false;

    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 20000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 100000;
    cfg.min_raise_put_in = 100;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    vector<int> expected = {0, 100000, 10000, 20000, 40000};
    EXPECT_EQ(actions, expected);
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperTest, SprHeuristic_SortingDoesNotChangeBreak) {
    auto rules_unsorted = MakeRules();
    rules_unsorted.flop_bet_sizes_p_pot = {4.0, 0.5, 1.0, 2.0};
    rules_unsorted.min_spr_for_allin = 0.5;

    auto rules_sorted = MakeRules();
    rules_sorted.flop_bet_sizes_p_pot = {0.5, 1.0, 2.0, 4.0};
    rules_sorted.min_spr_for_allin = 0.5;

    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 20000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 100000;
    cfg.min_raise_put_in = 100;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper_unsorted(rules_unsorted);
    ActionIdAsChipsMapper mapper_sorted(rules_sorted);
    auto actions_unsorted = mapper_unsorted.getLegalActions(harness.view);
    auto actions_sorted = mapper_sorted.getLegalActions(harness.view);

    EXPECT_EQ(actions_unsorted, actions_sorted);
    ExpectInvariants(actions_unsorted, harness.view);
}

// Geometric bet/raise tests.
TEST(ActionIdAsChipsMapperTest, Geometric_StageGating_Preflop_NoGeometric) {
    auto rules = MakeRules();
    rules.preflop_bet_sizes_bb = {2.0};
    rules.add_geometric_bet = true;
    rules.add_geometric_raise = true;
    rules.add_min_raise = false;

    RoundViewConfig cfg;
    cfg.stage = PREFLOP;
    cfg.big_blind = 1000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 20000;
    cfg.min_raise_put_in = 1000;
    cfg.pot = 0;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    vector<int> expected = {0, 20000, 2000};
    EXPECT_EQ(actions, expected);
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperTest, Geometric_StageGating_River_NoGeometric) {
    auto rules = MakeRules();
    rules.river_bet_sizes_p_pot = {0.5};
    rules.add_geometric_bet = true;
    rules.add_geometric_raise = true;
    rules.add_min_raise = false;

    RoundViewConfig cfg;
    cfg.stage = RIVER;
    cfg.pot = 10000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 20000;
    cfg.min_raise_put_in = 100;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    vector<int> expected = {0, 20000, 5000};
    EXPECT_EQ(actions, expected);
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperTest, Geometric_FilteredBySpr_NotAdded) {
    auto rules = MakeRules();
    rules.flop_bet_sizes_p_pot.clear();
    rules.add_geometric_bet = true;
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.6;

    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 10000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 10000;
    cfg.min_raise_put_in = 100;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    int geometric = ComputeGeometricBetSize(cfg.stage, cfg.effective_stack, cfg.pot, cfg.to_call);
    EXPECT_FALSE(ContainsValue(actions, geometric));
    vector<int> expected = {0, 10000};
    EXPECT_EQ(actions, expected);
    ExpectInvariants(actions, harness.view);
}

// Collision and duplicate-action tests.
TEST(ActionIdAsChipsMapperTest, Collision_Rounding_PreflopBetSizes_NoDuplicates) {
    auto rules = MakeRules();
    rules.preflop_bet_sizes_bb = {2.0, 2.0004};
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;

    RoundViewConfig cfg;
    cfg.stage = PREFLOP;
    cfg.big_blind = 1000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 100000;
    cfg.min_raise_put_in = 1000;
    cfg.pot = 0;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    ExpectNoDuplicates(actions);
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperTest, Collision_MinRaiseReplacement_NoDuplicateMinRaise) {
    auto rules = MakeRules();
    rules.preflop_raise_size_p_bet = {1.1, 1.2, 1.3};
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;

    RoundViewConfig cfg;
    cfg.stage = PREFLOP;
    cfg.big_blind = 1000;
    cfg.to_call = 2000;
    cfg.already_bet = 0;
    cfg.effective_stack = 50000;
    cfg.min_raise_put_in = 3000;
    cfg.pot = 2000;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    EXPECT_EQ(CountValue(actions, 3000), 1);
    ExpectNoDuplicates(actions);
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperTest, Collision_EffectiveStack_NoDuplicateAllIn) {
    auto rules = MakeRules();
    rules.flop_bet_sizes_p_pot = {1.0};
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;

    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 50000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 50000;
    cfg.min_raise_put_in = 1000;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    EXPECT_EQ(CountValue(actions, 50000), 1);
    ExpectNoDuplicates(actions);
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperTest, Collision_Rounding_PostflopPotFractions_NoDuplicates) {
    auto rules = MakeRules();
    rules.flop_bet_sizes_p_pot = {0.50004, 0.50005};
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;

    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 10000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 50000;
    cfg.min_raise_put_in = 1000;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    ExpectNoDuplicates(actions);
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperTest, Collision_AlreadyBetRounding_NoDuplicates) {
    auto rules = MakeRules();
    rules.turn_bet_sizes_p_pot = {0.25004, 0.25005};
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;

    RoundViewConfig cfg;
    cfg.stage = TURN;
    cfg.pot = 20000;
    cfg.to_call = 0;
    cfg.already_bet = 4000;
    cfg.effective_stack = 60000;
    cfg.min_raise_put_in = 2000;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    ExpectNoDuplicates(actions);
    ExpectInvariants(actions, harness.view);
}

// Weird input edge cases.
TEST(ActionIdAsChipsMapperTest, WeirdInputs_NegativeBetSize_Ignored) {
    auto rules = MakeRules();
    rules.preflop_bet_sizes_bb = {2.0};
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;

    RoundViewConfig cfg;
    cfg.stage = PREFLOP;
    cfg.big_blind = 1000;
    cfg.to_call = 0;
    cfg.already_bet = 3000;
    cfg.effective_stack = 10000;
    cfg.min_raise_put_in = 1000;
    cfg.pot = 3000;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    for (int action : actions) {
        EXPECT_TRUE(action >= 0 || action == -1);
    }
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperTest, WeirdInputs_SmallPot_NoCrash) {
    auto rules = MakeRules();
    rules.flop_raise_size_p_bet = {1.1, 1.2};
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;

    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 1000;
    cfg.to_call = 900;
    cfg.already_bet = 0;
    cfg.effective_stack = 5000;
    cfg.min_raise_put_in = 1000;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    EXPECT_FALSE(actions.empty());
    ExpectInvariants(actions, harness.view);
}

// Golden snapshot pack A.
TEST(ActionIdAsChipsMapperTest, GoldenPackA) {
    struct GoldenCase {
        string name;
        RoundViewConfig cfg;
        ActionIdAsChipsMapper::BetSizeRules rules;
        vector<int> expected;
    };

    vector<GoldenCase> cases;

    {
        RoundViewConfig cfg;
        cfg.stage = PREFLOP;
        cfg.big_blind = 1000;
        cfg.small_blind = 500;
        cfg.to_call = 0;
        cfg.already_bet = 0;
        cfg.effective_stack = 100000;
        cfg.min_raise_put_in = 1000;
        cfg.pot = 0;
        auto rules = MakeRules();
        rules.preflop_bet_sizes_bb = {2.0, 2.5, 3.0};
        rules.add_min_raise = false;
        rules.min_spr_for_allin = 0.0;
        cases.push_back({"Golden1_PreflopOpen", cfg, rules, {0, 100000, 2000, 2500, 3000}});
    }

    {
        RoundViewConfig cfg;
        cfg.stage = PREFLOP;
        cfg.big_blind = 1000;
        cfg.small_blind = 500;
        cfg.to_call = 500;
        cfg.already_bet = 500;
        cfg.effective_stack = 100000;
        cfg.min_raise_put_in = 1500;
        cfg.pot = 1500;
        auto rules = MakeRules();
        rules.preflop_bet_sizes_bb = {2.0, 2.5, 3.0};
        rules.add_min_raise = false;
        rules.min_spr_for_allin = 0.0;
        cases.push_back({"Golden2_PreflopFromSB", cfg, rules, {-1, 500, 100000, 1500, 2000, 2500}});
    }

    {
        RoundViewConfig cfg;
        cfg.stage = PREFLOP;
        cfg.big_blind = 1000;
        cfg.small_blind = 500;
        cfg.to_call = 2000;
        cfg.already_bet = 1000;
        cfg.effective_stack = 50000;
        cfg.min_raise_put_in = 4000;
        cfg.pot = 3000;
        auto rules = MakeRules();
        rules.preflop_raise_size_p_bet = {2.0, 3.0};
        rules.add_min_raise = false;
        rules.min_spr_for_allin = 0.0;
        cases.push_back({"Golden3_PreflopFacingRaise", cfg, rules, {-1, 2000, 50000, 5000, 8000}});
    }

    {
        RoundViewConfig cfg;
        cfg.stage = PREFLOP;
        cfg.big_blind = 1000;
        cfg.to_call = 1000;
        cfg.already_bet = 0;
        cfg.effective_stack = 3000;
        cfg.min_raise_put_in = 3000;
        cfg.pot = 1000;
        auto rules = MakeRules();
        cases.push_back({"Golden4_MinRaiseAllInEarlyReturn", cfg, rules, {-1, 1000, 3000}});
    }

    {
        RoundViewConfig cfg;
        cfg.stage = FLOP;
        cfg.pot = 12000;
        cfg.to_call = 0;
        cfg.already_bet = 0;
        cfg.effective_stack = 60000;
        cfg.min_raise_put_in = 2000;
        auto rules = MakeRules();
        rules.flop_bet_sizes_p_pot = {0.5, 1.0};
        rules.add_min_raise = false;
        rules.add_geometric_bet = false;
        rules.min_spr_for_allin = 0.0;
        cases.push_back({"Golden5_FlopBetSizing", cfg, rules, {0, 60000, 6000, 12000}});
    }

    {
        RoundViewConfig cfg;
        cfg.stage = FLOP;
        cfg.pot = 20000;
        cfg.to_call = 8000;
        cfg.already_bet = 4000;
        cfg.effective_stack = 70000;
        cfg.min_raise_put_in = 16000;
        auto rules = MakeRules();
        rules.flop_raise_size_p_bet = {2.0, 2.5};
        rules.add_min_raise = false;
        rules.add_geometric_raise = false;
        rules.min_spr_for_allin = 0.0;
        cases.push_back({"Golden6_FlopRaiseSizing", cfg, rules, {-1, 8000, 70000, 20000, 26000}});
    }

    {
        RoundViewConfig cfg;
        cfg.stage = TURN;
        cfg.pot = 15000;
        cfg.to_call = 5000;
        cfg.already_bet = 0;
        cfg.effective_stack = 60000;
        cfg.min_raise_put_in = 10000;
        auto rules = MakeRules();
        rules.turn_raise_size_p_bet = {1.5, 2.0};
        rules.add_min_raise = false;
        rules.min_spr_for_allin = 0.0;
        cases.push_back({"Golden7_MinRaiseInsertionTriggered", cfg, rules, {-1, 5000, 60000, 10000}});
    }

    {
        RoundViewConfig cfg;
        cfg.stage = FLOP;
        cfg.pot = 3000;
        cfg.to_call = 0;
        cfg.already_bet = 0;
        cfg.effective_stack = 9000;
        cfg.min_raise_put_in = 100;
        auto rules = MakeRules();
        rules.flop_bet_sizes_p_pot = {0.33, 0.5};
        rules.add_geometric_bet = true;
        rules.add_min_raise = false;
        rules.min_spr_for_allin = 0.0;
        cases.push_back({"Golden8_GeometricAppended", cfg, rules, {0, 9000, 990, 1500, 1369}});
    }

    {
        RoundViewConfig cfg;
        cfg.stage = FLOP;
        cfg.pot = 3000;
        cfg.to_call = 0;
        cfg.already_bet = 0;
        cfg.effective_stack = 10500;
        cfg.min_raise_put_in = 100;
        auto rules = MakeRules();
        rules.flop_bet_sizes_p_pot = {0.5, 1.0};
        rules.add_geometric_bet = true;
        rules.add_min_raise = false;
        rules.min_spr_for_allin = 0.0;
        cases.push_back({"Golden9_GeometricEqualsExisting", cfg, rules, {0, 10500, 1500, 3000}});
    }

    {
        RoundViewConfig cfg;
        cfg.stage = FLOP;
        cfg.pot = 10000;
        cfg.to_call = 0;
        cfg.already_bet = 0;
        cfg.effective_stack = 20000;
        cfg.min_raise_put_in = 100;
        auto rules = MakeRules();
        rules.flop_bet_sizes_p_pot = {0.3, 1.0, 2.0};
        rules.min_spr_for_allin = 1.0;
        rules.add_min_raise = false;
        cases.push_back({"Golden10_SprBreak", cfg, rules, {0, 20000, 3000}});
    }

    {
        RoundViewConfig cfg;
        cfg.stage = PREFLOP;
        cfg.big_blind = 1000;
        cfg.to_call = 1000;
        cfg.already_bet = 0;
        cfg.effective_stack = 50000;
        cfg.min_raise_put_in = -1;
        cfg.pot = 1000;
        cfg.only_call_or_fold = false;
        auto rules = MakeRules();
        rules.preflop_bet_sizes_bb = {2.0};
        rules.add_min_raise = false;
        cases.push_back({"Golden11_NoRaisesAllowed", cfg, rules, {-1, 1000}});
    }

    {
        RoundViewConfig cfg;
        cfg.stage = FLOP;
        cfg.pot = 10000;
        cfg.to_call = 0;
        cfg.already_bet = 0;
        cfg.effective_stack = 50000;
        cfg.min_raise_put_in = -1;
        cfg.only_call_or_fold = false;
        auto rules = MakeRules();
        rules.flop_bet_sizes_p_pot = {0.5};
        cases.push_back({"Golden12_NoRaisesAllowed_CheckOnly", cfg, rules, {0}});
    }

    for (const auto& test_case : cases) {
        SCOPED_TRACE(test_case.name);
        RoundViewHarness harness(test_case.cfg);
        ActionIdAsChipsMapper mapper(test_case.rules);
        auto actions = mapper.getLegalActions(harness.view);
        EXPECT_EQ(actions, test_case.expected);
        ExpectInvariants(actions, harness.view);
    }
}

// Golden snapshot pack B.
TEST(ActionIdAsChipsMapperTest, GoldenPackB) {
    struct GoldenCase {
        string name;
        RoundViewConfig cfg;
        ActionIdAsChipsMapper::BetSizeRules rules;
        vector<int> expected;
    };

    vector<GoldenCase> cases;

    {
        RoundViewConfig cfg;
        cfg.stage = PREFLOP;
        cfg.big_blind = 1000;
        cfg.small_blind = 500;
        cfg.to_call = 0;
        cfg.already_bet = 0;
        cfg.effective_stack = 100000;
        cfg.min_raise_put_in = 1000;
        cfg.pot = 0;
        auto rules = MakeRules();
        rules.preflop_bet_sizes_bb = {2.0, 3.0};
        rules.add_min_raise = true;
        cases.push_back({"B1_PreflopOpen_AddMinRaise", cfg, rules, {0, 100000, 1000, 2000, 3000}});
    }

    {
        RoundViewConfig cfg;
        cfg.stage = TURN;
        cfg.pot = 20000;
        cfg.to_call = 0;
        cfg.already_bet = 0;
        cfg.effective_stack = 60000;
        cfg.min_raise_put_in = 2000;
        auto rules = MakeRules();
        rules.turn_bet_sizes_p_pot = {0.25, 0.5};
        rules.add_min_raise = true;
        cases.push_back({"B2_TurnBet_AddMinRaise", cfg, rules, {0, 60000, 2000, 5000, 10000}});
    }

    {
        RoundViewConfig cfg;
        cfg.stage = RIVER;
        cfg.pot = 15000;
        cfg.to_call = 5000;
        cfg.already_bet = 0;
        cfg.effective_stack = 80000;
        cfg.min_raise_put_in = 8000;
        auto rules = MakeRules();
        rules.river_raise_size_p_bet = {2.0, 3.0, 4.0};
        rules.min_spr_for_allin = 1.5;
        cases.push_back({"B3_RiverRaise_SprBreak", cfg, rules, {-1, 5000, 80000, 10000, 15000}});
    }

    {
        RoundViewConfig cfg;
        cfg.stage = FLOP;
        cfg.pot = 8000;
        cfg.to_call = 2000;
        cfg.already_bet = 0;
        cfg.effective_stack = 12000;
        cfg.min_raise_put_in = 3000;
        auto rules = MakeRules();
        rules.flop_raise_size_p_bet = {2.0};
        rules.add_geometric_raise = true;
        rules.add_min_raise = false;
        cases.push_back({"B4_FlopRaise_GeometricAppended", cfg, rules, {-1, 2000, 12000, 4000, 4211}});
    }

    {
        RoundViewConfig cfg;
        cfg.stage = FLOP;
        cfg.pot = 8000;
        cfg.to_call = 2000;
        cfg.already_bet = 0;
        cfg.effective_stack = 10720;
        cfg.min_raise_put_in = 3000;
        auto rules = MakeRules();
        rules.flop_raise_size_p_bet = {2.0};
        rules.add_geometric_raise = true;
        rules.add_min_raise = false;
        cases.push_back({"B5_FlopRaise_GeometricEqualsExisting", cfg, rules, {-1, 2000, 10720, 4000}});
    }

    {
        RoundViewConfig cfg;
        cfg.stage = FLOP;
        cfg.pot = 10000;
        cfg.to_call = 0;
        cfg.already_bet = 0;
        cfg.effective_stack = 3000;
        cfg.min_raise_put_in = 2000;
        auto rules = MakeRules();
        rules.flop_bet_sizes_p_pot.clear();
        rules.add_geometric_bet = true;
        rules.add_min_raise = false;
        cases.push_back({"B6_GeometricBelowMinRaise", cfg, rules, {0, 3000, 2000}});
    }

    {
        RoundViewConfig cfg;
        cfg.stage = PREFLOP;
        cfg.big_blind = 1000;
        cfg.to_call = 1500;
        cfg.already_bet = 500;
        cfg.effective_stack = 50000;
        cfg.min_raise_put_in = 3000;
        cfg.pot = 2000;
        auto rules = MakeRules();
        rules.preflop_raise_size_p_bet = {1.5, 2.0};
        rules.add_min_raise = false;
        cases.push_back({"B7_PreflopRaise_MinRaiseTriggered", cfg, rules, {-1, 1500, 50000, 3000, 3500}});
    }

    {
        RoundViewConfig cfg;
        cfg.stage = TURN;
        cfg.pot = 20000;
        cfg.to_call = 0;
        cfg.already_bet = 4000;
        cfg.effective_stack = 60000;
        cfg.min_raise_put_in = 2000;
        auto rules = MakeRules();
        rules.turn_bet_sizes_p_pot = {0.25, 0.5, 1.0};
        rules.add_min_raise = false;
        cases.push_back({"B8_TurnBet_AlreadyBetTriggersMinRaise", cfg, rules, {0, 60000, 2000, 6000, 16000}});
    }

    {
        RoundViewConfig cfg;
        cfg.stage = FLOP;
        cfg.pot = 25000;
        cfg.to_call = 3000;
        cfg.already_bet = 0;
        cfg.effective_stack = 50000;
        cfg.min_raise_put_in = 6000;
        auto rules = MakeRules();
        rules.flop_raise_size_p_bet = {3.0};
        rules.add_min_raise = true;
        cases.push_back({"B9_FlopRaise_AddMinRaise", cfg, rules, {-1, 3000, 50000, 6000, 9000}});
    }

    {
        RoundViewConfig cfg;
        cfg.stage = RIVER;
        cfg.pot = 18000;
        cfg.to_call = 0;
        cfg.already_bet = 0;
        cfg.effective_stack = 25000;
        cfg.min_raise_put_in = 1000;
        auto rules = MakeRules();
        rules.river_bet_sizes_p_pot.clear();
        rules.add_min_raise = false;
        cases.push_back({"B10_RiverBet_EmptySizes", cfg, rules, {0, 25000}});
    }

    for (const auto& test_case : cases) {
        SCOPED_TRACE(test_case.name);
        RoundViewHarness harness(test_case.cfg);
        ActionIdAsChipsMapper mapper(test_case.rules);
        auto actions = mapper.getLegalActions(harness.view);
        EXPECT_EQ(actions, test_case.expected);
        ExpectInvariants(actions, harness.view);
    }
}

TEST(ActionIdAsChipsMapperTest, GoldenPackB_Edges) {
    struct GoldenCase {
        string name;
        RoundViewConfig cfg;
        ActionIdAsChipsMapper::BetSizeRules rules;
        vector<int> expected;
    };

    vector<GoldenCase> cases;

    {
        RoundViewConfig cfg;
        cfg.stage = FLOP;
        cfg.pot = 10000;
        cfg.to_call = 2000;
        cfg.already_bet = 0;
        cfg.effective_stack = 12000;
        cfg.min_raise_put_in = -1;
        cfg.only_call_or_fold = false;
        auto rules = MakeRules();
        rules.flop_raise_size_p_bet = {2.0};
        rules.add_min_raise = false;
        cases.push_back({"B11_NoRaisesAllowed_Postflop", cfg, rules, {-1, 2000}});
    }

    {
        RoundViewConfig cfg;
        cfg.stage = TURN;
        cfg.pot = 0;
        cfg.to_call = 12000;
        cfg.already_bet = 0;
        cfg.effective_stack = 9000;
        cfg.min_raise_put_in = 0;
        cfg.only_call_or_fold = false;
        auto rules = MakeRules();
        cases.push_back({"B12_CallIsAllIn_Clamp", cfg, rules, {-1, 9000}});
    }

    for (const auto& test_case : cases) {
        SCOPED_TRACE(test_case.name);
        RoundViewHarness harness(test_case.cfg);
        ActionIdAsChipsMapper mapper(test_case.rules);
        auto actions = mapper.getLegalActions(harness.view);
        EXPECT_EQ(actions, test_case.expected);
        ExpectInvariants(actions, harness.view);
    }
}
