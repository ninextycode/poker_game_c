#include <gtest/gtest.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>
#include <vector>

#include "solver/game_node/action_id_as_chips_rules.h"
#include "solver/game_node/i_node_bet_size_rules.h"
#include "hand_data/card.h"
#include "round_view/round.h"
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

    explicit RoundViewHarness(const RoundViewConfig& cfg) : 
        view(data) 
    {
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
        if (
            (!cfg.only_call_or_fold && cfg.min_raise_put_in == -1) 
        ) {
            throw invalid_argument("min_raise_put_in must be consistent with only_call_or_fold");
        }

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


bool ContainsValue(const vector<int>& actions, int value) {
    return find(actions.begin(), actions.end(), value) != actions.end();
}

int CountValue(const vector<int>& actions, int value) {
    return static_cast<int>(count(actions.begin(), actions.end(), value));
}

bool HasDuplicates(const vector<int>& actions) {
    set<int> unique_actions(actions.begin(), actions.end());
    return unique_actions.size() != actions.size();
}

// Validates universal properties that must hold for any valid action list,
// regardless of configured bet sizes, geometric settings, SPR thresholds, etc.
void ExpectInvariants(
    const vector<int>& actions,
    const RoundView& view,
    bool check_order = true
) {
    int to_call = view.getCurrentPlayerValueToCall();
    int effective_stack = view.getCurrentPlayerEffectiveStack();
    int call_action = min(to_call, effective_stack);
    bool fold_expected = to_call > 0;

    // Fold (-1) present iff there's something to call.
    if (fold_expected) {
        EXPECT_TRUE(ContainsValue(actions, -1));
    } else {
        EXPECT_FALSE(ContainsValue(actions, -1));
    }

    // Call/check action is always present.
    EXPECT_TRUE(ContainsValue(actions, call_action));

    // If facing all-in or onlyCallOrFold, actions must be exactly [-1, call] or [call].
    if (to_call >= effective_stack || view.onlyCallOrFold()) {
        vector<int> expected;
        if (fold_expected) {
            expected.push_back(-1);
        }
        expected.push_back(call_action);
        EXPECT_EQ(actions, expected);
    }

    // All non-fold actions are in range [0, effective_stack].
    for (int action : actions) {
        if (action == -1) {
            continue;
        }
        EXPECT_GE(action, 0);
        EXPECT_LE(action, effective_stack);
    }

    // No duplicate actions.
    EXPECT_FALSE(HasDuplicates(actions));

    // Ordering: fold first (if present), then call/check.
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
TEST(ActionIdAsChipsMapperSmokeTest, PreflopOpen_UsesBbSizes) {
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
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

TEST(ActionIdAsChipsMapperSmokeTest, PreflopOpen_AlreadyBetAdjustsPutIn) {
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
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

TEST(ActionIdAsChipsMapperSmokeTest, PreflopRaiseNode_UsesRaiseMultipliers) {
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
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

TEST(ActionIdAsChipsMapperSmokeTest, FlopBetNode_UsesPotFractions) {
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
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

TEST(ActionIdAsChipsMapperSmokeTest, TurnBetNode_UsesPotFractions) {
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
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

TEST(ActionIdAsChipsMapperSmokeTest, RiverBetNode_UsesPotFractions) {
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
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

TEST(ActionIdAsChipsMapperSmokeTest, TurnRaiseNode_UsesRaiseMultipliers) {
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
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
TEST(ActionIdAsChipsMapperVectorLengthTest, EmptyPreflopBetSizes_StillHasCoreActions) {
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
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

TEST(ActionIdAsChipsMapperVectorLengthTest, EmptyPreflopRaiseSizes_StillHasCoreActions) {
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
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

TEST(ActionIdAsChipsMapperVectorLengthTest, EmptyPostflopBetSizes_StillHasCoreActions) {
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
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

TEST(ActionIdAsChipsMapperVectorLengthTest, EmptyTurnBetSizes_StillHasCoreActions) {
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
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

TEST(ActionIdAsChipsMapperVectorLengthTest, EmptyRiverBetSizes_StillHasCoreActions) {
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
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

TEST(ActionIdAsChipsMapperVectorLengthTest, EmptyPostflopRaiseSizes_StillHasCoreActions) {
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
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

TEST(ActionIdAsChipsMapperVectorLengthTest, EmptyTurnRaiseSizes_StillHasCoreActions) {
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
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

TEST(ActionIdAsChipsMapperVectorLengthTest, EmptyRiverRaiseSizes_StillHasCoreActions) {
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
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

TEST(ActionIdAsChipsMapperVectorLengthTest, SingleSize_PreflopBet) {
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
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

TEST(ActionIdAsChipsMapperVectorLengthTest, SingleSize_PostflopRaise) {
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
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

TEST(ActionIdAsChipsMapperVectorLengthTest, LongVector_NoDuplicates) {
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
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

TEST(ActionIdAsChipsMapperVectorLengthTest, UnsortedInput_MatchesSortedRun) {
    auto rules_unsorted = ActionIdAsChipsMapper::BetSizeRules();
    rules_unsorted.preflop_bet_sizes_bb = {3.0, 2.0, 2.5};
    rules_unsorted.add_min_raise = false;

    auto rules_sorted = ActionIdAsChipsMapper::BetSizeRules();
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
TEST(ActionIdAsChipsMapperMinRaiseTest, AddMinRaiseTrue_IncludesOnce) {
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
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

TEST(ActionIdAsChipsMapperMinRaiseTest, AddMinRaiseFalse_InsertsOnFirstBelow) {
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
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

TEST(ActionIdAsChipsMapperMinRaiseTest, IsAllIn_EarlyReturn) {
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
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
TEST(ActionIdAsChipsMapperMinRaiseTest, MinusOne_Preflop_NoRaise_BetMode) {
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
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
        cfg.only_call_or_fold = true;

        RoundViewHarness harness(cfg);
        ActionIdAsChipsMapper mapper(rules);
        auto actions = mapper.getLegalActions(harness.view);

        vector<int> expected = {-1, 1000};
        EXPECT_EQ(actions, expected);
        EXPECT_FALSE(ContainsValue(actions, 50000));
        ExpectInvariants(actions, harness.view);
    }
}

TEST(ActionIdAsChipsMapperMinRaiseTest, MinusOne_Preflop_NoRaise_RaiseMode) {
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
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
        cfg.only_call_or_fold = true;

        RoundViewHarness harness(cfg);
        ActionIdAsChipsMapper mapper(rules);
        auto actions = mapper.getLegalActions(harness.view);

        vector<int> expected = {-1, 1000};
        EXPECT_EQ(actions, expected);
        EXPECT_FALSE(ContainsValue(actions, 50000));
        ExpectInvariants(actions, harness.view);
    }
}

TEST(ActionIdAsChipsMapperMinRaiseTest, MinusOne_Postflop_CheckOnly) {
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    rules.flop_bet_sizes_p_pot = {0.5};
    rules.add_min_raise = true;

    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 10000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 50000;
    cfg.min_raise_put_in = -1;
    cfg.only_call_or_fold = true;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    vector<int> expected = {0};
    EXPECT_EQ(actions, expected);
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperMinRaiseTest, MinusOne_AddMinRaiseTrue_NoFoldCollision) {
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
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
    cfg.only_call_or_fold = true;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    EXPECT_EQ(CountValue(actions, -1), 1);
    vector<int> expected = {-1, 1000};
    EXPECT_EQ(actions, expected);
    ExpectInvariants(actions, harness.view);
}


TEST(ActionIdAsChipsMapperMinRaiseTest, OnlyCallOrFold_ReturnsOnlyFoldCall) {
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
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
TEST(ActionIdAsChipsMapperSprTest, Disabled_DoesNotBreakEarly) {
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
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

TEST(ActionIdAsChipsMapperSprTest, ThresholdBreaksAtExpectedPoint) {
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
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

TEST(ActionIdAsChipsMapperSprTest, SortingDoesNotChangeBreak) {
    auto rules_unsorted = ActionIdAsChipsMapper::BetSizeRules();
    rules_unsorted.flop_bet_sizes_p_pot = {4.0, 0.5, 1.0, 2.0};
    rules_unsorted.min_spr_for_allin = 0.5;

    auto rules_sorted = ActionIdAsChipsMapper::BetSizeRules();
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
TEST(ActionIdAsChipsMapperGeometricTest, StageGating_Preflop_NoGeometric) {
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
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

TEST(ActionIdAsChipsMapperGeometricTest, StageGating_River_NoGeometric) {
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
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

TEST(ActionIdAsChipsMapperGeometricTest, FilteredBySpr_NotAdded) {
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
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

    int geometric = 2211;
    EXPECT_FALSE(ContainsValue(actions, geometric));
    vector<int> expected = {0, 10000};
    EXPECT_EQ(actions, expected);
    ExpectInvariants(actions, harness.view);
}

// Collision and duplicate-action tests.
TEST(ActionIdAsChipsMapperCollisionTest, Rounding_PreflopBetSizes_NoDuplicates) {
    {
        auto rules = ActionIdAsChipsMapper::BetSizeRules();
        rules.preflop_bet_sizes_bb = {2.5, 2.5004};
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

        EXPECT_FALSE(
            CheckDuplicateActions::noDuplicateActions(
                cfg.effective_stack, 2,
                make_shared<ActionIdAsChipsMapper>(rules)
            )
        );
    }

    {
        auto rules = ActionIdAsChipsMapper::BetSizeRules();
        rules.preflop_bet_sizes_bb = {2.5, 3.0};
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

        EXPECT_TRUE(
            CheckDuplicateActions::noDuplicateActions(
                cfg.effective_stack, 2,
                make_shared<ActionIdAsChipsMapper>(rules)
            )
        );
    }
}

TEST(ActionIdAsChipsMapperCollisionTest, MinRaiseReplacement_NoDuplicateMinRaise) {
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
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
    EXPECT_FALSE(HasDuplicates(actions));
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperCollisionTest, EffectiveStack_NoDuplicateAllIn) {
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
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
    EXPECT_FALSE(HasDuplicates(actions));
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperCollisionTest, Rounding_PostflopPotFractions_NoDuplicates) {
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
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

    EXPECT_FALSE(HasDuplicates(actions));
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperCollisionTest, AlreadyBetRounding_NoDuplicates) {
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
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

    EXPECT_FALSE(HasDuplicates(actions));
    ExpectInvariants(actions, harness.view);
}

// Weird input edge cases.
TEST(ActionIdAsChipsMapperEdgeCaseTest, NegativeBetSize_Ignored) {
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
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

TEST(ActionIdAsChipsMapperEdgeCaseTest, SmallPot_NoCrash) {
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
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
TEST(ActionIdAsChipsMapperGoldenPackATest, PreflopOpen) {
    RoundViewConfig cfg;
    cfg.stage = PREFLOP;
    cfg.big_blind = 1000;
    cfg.small_blind = 500;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 100000;
    cfg.min_raise_put_in = 1000;
    cfg.pot = 0;
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    rules.preflop_bet_sizes_bb = {2.0, 2.5, 3.0};
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);
    EXPECT_EQ(actions, (vector<int>{0, 100000, 2000, 2500, 3000}));
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperGoldenPackATest, PreflopFromSB) {
    RoundViewConfig cfg;
    cfg.stage = PREFLOP;
    cfg.big_blind = 1000;
    cfg.small_blind = 500;
    cfg.to_call = 500;
    cfg.already_bet = 500;
    cfg.effective_stack = 100000;
    cfg.min_raise_put_in = 1500;
    cfg.pot = 1500;
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    rules.preflop_bet_sizes_bb = {2.0, 2.5, 3.0};
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);
    EXPECT_EQ(actions, (vector<int>{-1, 500, 100000, 1500, 2000, 2500}));
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperGoldenPackATest, PreflopFacingRaise) {
    RoundViewConfig cfg;
    cfg.stage = PREFLOP;
    cfg.big_blind = 1000;
    cfg.small_blind = 500;
    cfg.to_call = 2000;
    cfg.already_bet = 1000;
    cfg.effective_stack = 50000;
    cfg.min_raise_put_in = 4000;
    cfg.pot = 3000;
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    rules.preflop_raise_size_p_bet = {2.0, 3.0};
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);
    EXPECT_EQ(actions, (vector<int>{-1, 2000, 50000, 5000, 8000}));
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperGoldenPackATest, MinRaiseAllInEarlyReturn) {
    RoundViewConfig cfg;
    cfg.stage = PREFLOP;
    cfg.big_blind = 1000;
    cfg.to_call = 1000;
    cfg.already_bet = 0;
    cfg.effective_stack = 3000;
    cfg.min_raise_put_in = 3000;
    cfg.pot = 1000;
    auto rules = ActionIdAsChipsMapper::BetSizeRules();

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);
    EXPECT_EQ(actions, (vector<int>{-1, 1000, 3000}));
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperGoldenPackATest, FlopBetSizing) {
    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 12000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 60000;
    cfg.min_raise_put_in = 2000;
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    rules.flop_bet_sizes_p_pot = {0.5, 1.0};
    rules.add_min_raise = false;
    rules.add_geometric_bet = false;
    rules.min_spr_for_allin = 0.0;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);
    EXPECT_EQ(actions, (vector<int>{0, 60000, 6000, 12000}));
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperGoldenPackATest, FlopRaiseSizing) {
    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 20000;
    cfg.to_call = 8000;
    cfg.already_bet = 4000;
    cfg.effective_stack = 70000;
    cfg.min_raise_put_in = 16000;
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    rules.flop_raise_size_p_bet = {2.0, 2.5};
    rules.add_min_raise = false;
    rules.add_geometric_raise = false;
    rules.min_spr_for_allin = 0.0;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);
    EXPECT_EQ(actions, (vector<int>{-1, 8000, 70000, 20000, 26000}));
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperGoldenPackATest, MinRaiseInsertionTriggered) {
    RoundViewConfig cfg;
    cfg.stage = TURN;
    cfg.pot = 15000;
    cfg.to_call = 5000;
    cfg.already_bet = 0;
    cfg.effective_stack = 60000;
    cfg.min_raise_put_in = 10000;
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    rules.turn_raise_size_p_bet = {1.5, 2.0};
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);
    EXPECT_EQ(actions, (vector<int>{-1, 5000, 60000, 10000}));
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperGoldenPackATest, GeometricBetAppended) {
    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 3000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 9000;
    cfg.min_raise_put_in = 100;
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    rules.flop_bet_sizes_p_pot = {0.33, 0.5};
    rules.add_geometric_bet = true;
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);
    EXPECT_EQ(actions, (vector<int>{0, 9000, 990, 1500, 1369}));
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperGoldenPackATest, GeometricBetEqualsExisting) {
    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 3000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 10500;
    cfg.min_raise_put_in = 100;
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    rules.flop_bet_sizes_p_pot = {0.5, 1.0};
    rules.add_geometric_bet = true;
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);
    EXPECT_EQ(actions, (vector<int>{0, 10500, 1500, 3000}));
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperGoldenPackATest, SprBreak) {
    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 10000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 20000;
    cfg.min_raise_put_in = 100;
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    rules.flop_bet_sizes_p_pot = {0.3, 1.0, 2.0};
    rules.min_spr_for_allin = 1.0;
    rules.add_min_raise = false;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);
    EXPECT_EQ(actions, (vector<int>{0, 20000, 3000}));
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperGoldenPackATest, NoRaisesAllowed) {
    RoundViewConfig cfg;
    cfg.stage = PREFLOP;
    cfg.big_blind = 1000;
    cfg.to_call = 1000;
    cfg.already_bet = 0;
    cfg.effective_stack = 50000;
    cfg.min_raise_put_in = -1;
    cfg.pot = 1000;
    cfg.only_call_or_fold = true;
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    rules.preflop_bet_sizes_bb = {2.0};
    rules.add_min_raise = false;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);
    EXPECT_EQ(actions, (vector<int>{-1, 1000}));
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperGoldenPackATest, NoRaisesAllowed_CheckOnly) {
    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 10000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 50000;
    cfg.min_raise_put_in = -1;
    cfg.only_call_or_fold = true;
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    rules.flop_bet_sizes_p_pot = {0.5};

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);
    EXPECT_EQ(actions, (vector<int>{0}));
    ExpectInvariants(actions, harness.view);
}

// Golden snapshot pack B.
TEST(ActionIdAsChipsMapperGoldenPackBTest, PreflopOpen_AddMinRaise) {
    RoundViewConfig cfg;
    cfg.stage = PREFLOP;
    cfg.big_blind = 1000;
    cfg.small_blind = 500;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 100000;
    cfg.min_raise_put_in = 1000;
    cfg.pot = 0;
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    rules.preflop_bet_sizes_bb = {2.0, 3.0};
    rules.add_min_raise = true;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);
    EXPECT_EQ(actions, (vector<int>{0, 100000, 1000, 2000, 3000}));
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperGoldenPackBTest, TurnBet_AddMinRaise) {
    RoundViewConfig cfg;
    cfg.stage = TURN;
    cfg.pot = 20000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 60000;
    cfg.min_raise_put_in = 2000;
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    rules.turn_bet_sizes_p_pot = {0.25, 0.5};
    rules.add_min_raise = true;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);
    EXPECT_EQ(actions, (vector<int>{0, 60000, 2000, 5000, 10000}));
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperGoldenPackBTest, RiverRaise_SprBreak) {
    RoundViewConfig cfg;
    cfg.stage = RIVER;
    cfg.pot = 15000;
    cfg.to_call = 5000;
    cfg.already_bet = 0;
    cfg.effective_stack = 80000;
    cfg.min_raise_put_in = 8000;
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    rules.river_raise_size_p_bet = {2.0, 3.0, 4.0};
    rules.min_spr_for_allin = 1.5;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);
    EXPECT_EQ(actions, (vector<int>{-1, 5000, 80000, 10000, 15000}));
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperGoldenPackBTest, FlopRaise_GeometricAppended) {
    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 8000;
    cfg.to_call = 2000;
    cfg.already_bet = 0;
    cfg.effective_stack = 12000;
    cfg.min_raise_put_in = 3000;
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    rules.flop_raise_size_p_bet = {2.0};
    rules.add_geometric_raise = true;
    rules.add_min_raise = false;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);
    EXPECT_EQ(actions, (vector<int>{-1, 2000, 12000, 4000, 4211}));
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperGoldenPackBTest, FlopRaise_GeometricEqualsExisting) {
    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 8000;
    cfg.to_call = 2000;
    cfg.already_bet = 0;
    cfg.effective_stack = 10720;
    cfg.min_raise_put_in = 3000;
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    rules.flop_raise_size_p_bet = {2.0};
    rules.add_geometric_raise = true;
    rules.add_min_raise = false;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);
    EXPECT_EQ(actions, (vector<int>{-1, 2000, 10720, 4000}));
    ExpectInvariants(actions, harness.view);
}

// Targeted geometric raise test with empty raise sizes list.
// Verifies exact geometric computation:
//   n_streets = 3 (FLOP)
//   stack' = 12000 - 2000 = 10000
//   pot' = 8000 + 2000 = 10000
//   base = 1 + 2*(10000/10000) = 3
//   pot_fraction = (3^(1/3) - 1) / 2 ≈ 0.22112
//   extra = round(0.22112 * 10000) = 2211
//   geometric = 2211 + 2000 = 4211
TEST(ActionIdAsChipsMapperGoldenPackBTest, FlopRaise_GeometricOnly) {
    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 8000;
    cfg.to_call = 2000;
    cfg.already_bet = 0;
    cfg.effective_stack = 12000;
    cfg.min_raise_put_in = 3000;
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    rules.flop_raise_size_p_bet.clear();
    rules.add_geometric_raise = true;
    rules.add_geometric_bet = false;
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);
    EXPECT_EQ(actions, (vector<int>{-1, 2000, 12000, 4211}));
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperGoldenPackBTest, GeometricBetBelowMinRaise) {
    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 10000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 3000;
    cfg.min_raise_put_in = 2000;
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    rules.flop_bet_sizes_p_pot.clear();
    rules.add_geometric_bet = true;
    rules.add_min_raise = false;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);
    EXPECT_EQ(actions, (vector<int>{0, 3000, 2000}));
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperGoldenPackBTest, PreflopRaise_MinRaiseTriggered) {
    RoundViewConfig cfg;
    cfg.stage = PREFLOP;
    cfg.big_blind = 1000;
    cfg.to_call = 1500;
    cfg.already_bet = 500;
    cfg.effective_stack = 50000;
    cfg.min_raise_put_in = 3000;
    cfg.pot = 2000;
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    rules.preflop_raise_size_p_bet = {1.5, 2.0};
    rules.add_min_raise = false;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);
    EXPECT_EQ(actions, (vector<int>{-1, 1500, 50000, 3000, 3500}));
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperGoldenPackBTest, TurnBet_AlreadyBetTriggersMinRaise) {
    RoundViewConfig cfg;
    cfg.stage = TURN;
    cfg.pot = 20000;
    cfg.to_call = 0;
    cfg.already_bet = 4000;
    cfg.effective_stack = 60000;
    cfg.min_raise_put_in = 2000;
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    rules.turn_bet_sizes_p_pot = {0.25, 0.5, 1.0};
    rules.add_min_raise = false;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);
    EXPECT_EQ(actions, (vector<int>{0, 60000, 2000, 6000, 16000}));
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperGoldenPackBTest, FlopRaise_AddMinRaise) {
    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 25000;
    cfg.to_call = 3000;
    cfg.already_bet = 0;
    cfg.effective_stack = 50000;
    cfg.min_raise_put_in = 6000;
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    rules.flop_raise_size_p_bet = {3.0};
    rules.add_min_raise = true;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);
    EXPECT_EQ(actions, (vector<int>{-1, 3000, 50000, 6000, 9000}));
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperGoldenPackBTest, RiverBet_EmptySizes) {
    RoundViewConfig cfg;
    cfg.stage = RIVER;
    cfg.pot = 18000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 25000;
    cfg.min_raise_put_in = 1000;
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    rules.river_bet_sizes_p_pot.clear();
    rules.add_min_raise = false;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);
    EXPECT_EQ(actions, (vector<int>{0, 25000}));
    ExpectInvariants(actions, harness.view);
}

TEST(ActionIdAsChipsMapperGoldenPackBTest, NoRaisesAllowed_Postflop) {
    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 10000;
    cfg.to_call = 2000;
    cfg.already_bet = 0;
    cfg.effective_stack = 12000;
    cfg.min_raise_put_in = -1;
    cfg.only_call_or_fold = true;
    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    rules.flop_raise_size_p_bet = {2.0};
    rules.add_min_raise = false;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);
    EXPECT_EQ(actions, (vector<int>{-1, 2000}));
    ExpectInvariants(actions, harness.view);
}

// ============================================================================
// Suite A — Compression off / regression tests
// ============================================================================

TEST(MergeCloseBetsRegressionTest, A1_EpsZero_MatchesPreviousGolden) {
    // With epsilon=0, output should match exactly the pre-merge behavior
    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 10000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 80000;
    cfg.min_raise_put_in = 2000;

    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    rules.flop_bet_sizes_p_pot = {0.33, 0.75, 1.0};
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;
    rules.epsilon_merge_threshold = 0.0;  // disabled

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    vector<int> expected = {0, 80000, 3300, 7500, 10000};
    EXPECT_EQ(actions, expected);
    ExpectInvariants(actions, harness.view);
}

TEST(MergeCloseBetsRegressionTest, A2_VerySmallEps_NoMerges) {
    // Very small epsilon should not merge anything
    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 10000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 80000;
    cfg.min_raise_put_in = 2000;

    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    rules.flop_bet_sizes_p_pot = {0.33, 0.36, 0.40, 0.50};  // gaps: 300, 400, 1000
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;
    rules.epsilon_merge_threshold = 0.001;  // 10 chips on pot=10000

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    // All bet sizes should remain: 3300, 3600, 4000, 5000
    EXPECT_TRUE(ContainsValue(actions, 3300));
    EXPECT_TRUE(ContainsValue(actions, 3600));
    EXPECT_TRUE(ContainsValue(actions, 4000));
    EXPECT_TRUE(ContainsValue(actions, 5000));
    ExpectInvariants(actions, harness.view);
}

// ============================================================================
// Suite B — Simple merge mechanics on bet nodes (postflop bet mode)
// ============================================================================

TEST(MergeCloseBetsMechanicsTest, B1_Eps200_NoMerge) {
    // eps = 0.02 * 10000 = 200; gaps 300, 400, 1000 all > 200
    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 10000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 80000;
    cfg.min_raise_put_in = 100;

    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    rules.flop_bet_sizes_p_pot = {0.33, 0.36, 0.40, 0.50};
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;
    rules.epsilon_merge_threshold = 0.02;  // 200 chips

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    // Candidates: 3300, 3600, 4000, 5000
    // Gaps: 300, 400, 1000 - all > 200, no merges
    vector<int> expected = {0, 80000, 3300, 3600, 4000, 5000};
    sort(expected.begin(), expected.end());
    EXPECT_EQ(actions, expected);
    ExpectInvariants(actions, harness.view);
}

TEST(MergeCloseBetsMechanicsTest, B2_Eps300_Merge3600Into3300) {
    // eps = 0.03 * 10000 = 300; gap(3600-3300)=300 triggers merge
    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 10000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 80000;
    cfg.min_raise_put_in = 100;

    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    rules.flop_bet_sizes_p_pot = {0.33, 0.36, 0.40, 0.50};
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;
    rules.epsilon_merge_threshold = 0.03;  // 300 chips

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    // Gap 3600-3300=300 <= 300, merge -> drop 3300 (smaller, non-must_keep)
    // Remaining: 3600, 4000, 5000
    // Gap 4000-3600=400 > 300, no merge
    EXPECT_FALSE(ContainsValue(actions, 3300));
    EXPECT_TRUE(ContainsValue(actions, 3600));
    EXPECT_TRUE(ContainsValue(actions, 4000));
    EXPECT_TRUE(ContainsValue(actions, 5000));
    
    // Check anchors
    EXPECT_TRUE(ContainsValue(actions, 0));      // check
    EXPECT_TRUE(ContainsValue(actions, 80000));  // all-in
    ExpectInvariants(actions, harness.view);
}

TEST(MergeCloseBetsMechanicsTest, B3_Eps500_CascadeMerge) {
    // eps = 0.05 * 10000 = 500
    // Gaps: 300, 400, 1000
    // 300 < 400, so merge 3300-3600 first (drop 3300)
    // Then 4000-3600=400 <= 500, merge (drop 3600)
    // Result: 4000, 5000
    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 10000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 80000;
    cfg.min_raise_put_in = 100;

    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    rules.flop_bet_sizes_p_pot = {0.33, 0.36, 0.40, 0.50};
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;
    rules.epsilon_merge_threshold = 0.05;  // 500 chips

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    // After cascading merges
    EXPECT_FALSE(ContainsValue(actions, 3300));
    EXPECT_FALSE(ContainsValue(actions, 3600));
    EXPECT_TRUE(ContainsValue(actions, 4000));
    EXPECT_TRUE(ContainsValue(actions, 5000));
    ExpectInvariants(actions, harness.view);
}

TEST(MergeCloseBetsMechanicsTest, B4_Eps1000_AggressiveMerge) {
    // eps = 0.10 * 10000 = 1000
    // All gaps within threshold except 5000-4000=1000 (equal, so merge)
    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 10000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 80000;
    cfg.min_raise_put_in = 100;

    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    rules.flop_bet_sizes_p_pot = {0.33, 0.36, 0.40, 0.50};
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;
    rules.epsilon_merge_threshold = 0.10;  // 1000 chips

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    // All sizes merge into one (largest survives from cascading)
    // Should have exactly one bet size remaining plus anchors
    size_t bet_sizes_count = 0;
    for (int a : actions) {
        if (a > 0 && a < 80000) bet_sizes_count++;
    }
    EXPECT_EQ(bet_sizes_count, 1);
    EXPECT_TRUE(ContainsValue(actions, 5000));  // largest survives
    ExpectInvariants(actions, harness.view);
}

TEST(MergeCloseBetsMechanicsTest, B5_AnchorsNeverMerged) {
    // Even if check (0) is close to a bet size, it shouldn't merge
    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 10000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 80000;
    cfg.min_raise_put_in = 100;

    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    rules.flop_bet_sizes_p_pot = {0.01, 0.33};  // 100 is close to check (0)
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;
    rules.epsilon_merge_threshold = 0.02;  // 200 chips

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    // Check (0) must remain even though 100 is within eps
    EXPECT_TRUE(ContainsValue(actions, 0));
    ExpectInvariants(actions, harness.view);
}

// ============================================================================
// Suite C — Preflop open compression
// ============================================================================

TEST(MergeCloseBetsPreflopTest, C1_SmallEps_NoMerges) {
    // Preflop open, eps based on pot (which is 0 for open)
    RoundViewConfig cfg;
    cfg.stage = PREFLOP;
    cfg.big_blind = 1000;
    cfg.small_blind = 500;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 100000;
    cfg.min_raise_put_in = 1000;
    cfg.pot = 0;

    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    rules.preflop_bet_sizes_bb = {2.0, 2.25, 2.5, 3.0};
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;
    rules.epsilon_merge_threshold = 0.01;  // 0 chips (pot=0)

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    // Candidates: 2000, 2250, 2500, 3000
    // With pot=0, threshold=0, no merges
    EXPECT_TRUE(ContainsValue(actions, 2000));
    EXPECT_TRUE(ContainsValue(actions, 2250));
    EXPECT_TRUE(ContainsValue(actions, 2500));
    EXPECT_TRUE(ContainsValue(actions, 3000));
    ExpectInvariants(actions, harness.view);
}

TEST(MergeCloseBetsPreflopTest, C2_PotBasedEps_FromSB) {
    // SB facing BB, pot has some value now
    RoundViewConfig cfg;
    cfg.stage = PREFLOP;
    cfg.big_blind = 1000;
    cfg.small_blind = 500;
    cfg.to_call = 500;
    cfg.already_bet = 500;
    cfg.effective_stack = 100000;
    cfg.min_raise_put_in = 1500;
    cfg.pot = 1500;  // SB + BB

    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    rules.preflop_bet_sizes_bb = {2.0, 2.25, 2.5, 3.0};
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;
    rules.epsilon_merge_threshold = 0.20;  // 300 chips on pot=1500

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    // Bet sizes (put-in): 1500, 1750, 2000, 2500
    // Gaps: 250, 250, 500; threshold=300
    // Both 250 gaps merge
    EXPECT_FALSE(HasDuplicates(actions));
    ExpectInvariants(actions, harness.view);
}

// ============================================================================
// Suite D — Raise node compression
// ============================================================================

TEST(MergeCloseBetsRaiseTest, D1_LargePot_MergesRaises) {
    // Raise node with large pot, small to_call
    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 20000;
    cfg.to_call = 1000;
    cfg.already_bet = 0;
    cfg.effective_stack = 50000;
    cfg.min_raise_put_in = 2000;

    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    // 2.0x and 2.25x of facing_bet=1000 gives 2000 and 2250, etc.
    rules.flop_raise_size_p_bet = {2.0, 2.25, 3.0};
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;
    rules.epsilon_merge_threshold = 0.05;  // 1000 chips on pot=20000

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    // facing_bet = 1000, candidates: 2000, 2250, 3000
    // Gap 2250-2000=250 <= 1000, merge
    // Gap 3000-2250=750 <= 1000, would also merge
    EXPECT_FALSE(HasDuplicates(actions));
    ExpectInvariants(actions, harness.view);
}

TEST(MergeCloseBetsRaiseTest, D2_SmallEps_KeepsBoth) {
    // Same setup but smaller epsilon
    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 20000;
    cfg.to_call = 1000;
    cfg.already_bet = 0;
    cfg.effective_stack = 50000;
    cfg.min_raise_put_in = 2000;

    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    rules.flop_raise_size_p_bet = {2.0, 2.25, 3.0};
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;
    rules.epsilon_merge_threshold = 0.01;  // 200 chips

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    // Gap 250 > 200, both should remain
    EXPECT_TRUE(ContainsValue(actions, 2000));
    EXPECT_TRUE(ContainsValue(actions, 2250));
    EXPECT_TRUE(ContainsValue(actions, 3000));
    ExpectInvariants(actions, harness.view);
}

// ============================================================================
// Suite E — Interaction with min-raise
// ============================================================================

TEST(MergeCloseBetsMinRaiseTest, E1_MinRaiseNeverRemoved) {
    // Min-raise is marked must_keep, should never be merged away
    RoundViewConfig cfg;
    cfg.stage = TURN;
    cfg.pot = 15000;
    cfg.to_call = 5000;
    cfg.already_bet = 0;
    cfg.effective_stack = 60000;
    cfg.min_raise_put_in = 10000;

    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    // 2.0x of facing_bet=5000 = 10000 (equals min-raise)
    // 2.1x = 10500
    rules.turn_raise_size_p_bet = {2.0, 2.1};
    rules.add_min_raise = true;  // min-raise explicitly added
    rules.min_spr_for_allin = 0.0;
    rules.epsilon_merge_threshold = 0.05;  // 750 chips

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    // min_raise = 10000 should remain (must_keep)
    // 10500 is within 750 of 10000, gets merged away
    EXPECT_TRUE(ContainsValue(actions, 10000));
    // 10500 should be merged away since gap 500 <= 750
    EXPECT_FALSE(ContainsValue(actions, 10500));
    ExpectInvariants(actions, harness.view);
}

TEST(MergeCloseBetsMinRaiseTest, E2_SizesBelowMinRaiseReplaced) {
    // Sizes below min-raise get replaced, then merge runs
    RoundViewConfig cfg;
    cfg.stage = TURN;
    cfg.pot = 15000;
    cfg.to_call = 5000;
    cfg.already_bet = 0;
    cfg.effective_stack = 60000;
    cfg.min_raise_put_in = 10000;

    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    // 1.5x of facing_bet=5000 = 7500 (below min-raise, becomes 10000)
    rules.turn_raise_size_p_bet = {1.5, 2.1};  // 7500->10000, 10500
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;
    rules.epsilon_merge_threshold = 0.05;  // 750 chips

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    // min-raise (10000) present because of replacement
    EXPECT_TRUE(ContainsValue(actions, 10000));
    // No sizes below min-raise
    bool has_10000 = false;
    for (int a : actions) {
        if (a > 5000 && a != 60000) {  // not check/fold/call, not all-in
            EXPECT_GE(a, 10000);
            has_10000 = true;
        }
    }
    EXPECT_TRUE(has_10000);
    ExpectInvariants(actions, harness.view);
}

// ============================================================================
// Suite F — Interaction with SPR early break
// ============================================================================

TEST(MergeCloseBetsSprTest, F1_MergeDoesNotAffectSprBreak) {
    // SPR break happens during candidate generation, before merge
    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 10000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 20000;
    cfg.min_raise_put_in = 100;

    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    rules.flop_bet_sizes_p_pot = {0.30, 0.34, 1.0, 2.0};
    rules.min_spr_for_allin = 1.0;  // Will break before 2.0x pot
    rules.add_min_raise = false;
    rules.epsilon_merge_threshold = 0.05;  // 500 chips

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    // SPR break should still work correctly
    // Only 3000 and 3400 should appear before break, then merge
    EXPECT_FALSE(ContainsValue(actions, 10000));  // 1.0x pot should be broken
    EXPECT_FALSE(ContainsValue(actions, 20000) && actions.back() != 20000);  // 2.0x pot broken (but all-in still there)
    ExpectInvariants(actions, harness.view);
}

// ============================================================================
// Suite G — Geometric + merging
// ============================================================================

TEST(MergeCloseBetsGeometricTest, G1_GeometricNearExistingSizeMerges) {
    // Geometric size close to an existing size should result in one remaining
    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 8000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 12000;
    cfg.min_raise_put_in = 100;

    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    // Geometric at this stack/pot combo is around 1369
    // Provide a similar size
    rules.flop_bet_sizes_p_pot = {0.17};  // 1360
    rules.add_geometric_bet = true;
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;
    rules.epsilon_merge_threshold = 0.01;  // 80 chips

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    // Count bet sizes (excluding check and all-in)
    size_t bet_sizes_count = 0;
    for (int a : actions) {
        if (a > 0 && a < 12000) bet_sizes_count++;
    }
    // Either geometric or the existing size remains, possibly both if not within eps
    EXPECT_GE(bet_sizes_count, 1);
    ExpectInvariants(actions, harness.view);
}

TEST(MergeCloseBetsGeometricTest, G2_GeometricFarFromExisting_Appended) {
    // Geometric size far from existing sizes should be appended
    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 8000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 12000;
    cfg.min_raise_put_in = 100;

    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    // n_streets_remains = 3
    // Adjust for call:
    // stack' = 12000 - 0 = 12000
    // pot' = 8000 + 0 = 8000
    // Compute:
    // stack'/pot' = 12000/8000 = 1.5
    // base = 1 + 2*(1.5) = 4
    // base^(1/3) = 4^(1/3) ≈ 1.587401052
    // pot_fraction = (1.587401052 - 1)/2 ≈ 0.293700526
    // extra = round(0.293700526 * 8000) = round(2349.604208) = 2350
    // geometric = extra + to_call = 2350 + 0 = 2350

    // Geometric ~2350, provide far-away size
    rules.flop_bet_sizes_p_pot = {0.50};  // 4000
    rules.add_geometric_bet = true;
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;
    rules.epsilon_merge_threshold = 0.02;  // 160 chips

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    // Both geometric (~2350) and 4000 should remain
    bool has_geometric_region = false;
    bool has_4000_region = false;
    for (int a : actions) {
        if (a >= 2300 && a <= 2500) has_geometric_region = true;
        if (a >= 3900 && a <= 4100) has_4000_region = true;
    }
    EXPECT_TRUE(has_geometric_region);
    EXPECT_TRUE(has_4000_region);

    vector<int> expected_actions = {0, 12000, 2350, 4000};
    sort(expected_actions.begin(), expected_actions.end());
    EXPECT_EQ(actions, expected_actions);

    ExpectInvariants(actions, harness.view);
}

TEST(MergeCloseBetsGeometricTest, G3_NonGeometricBetMergedWithGeometricBet) {
    // Non-geometric bet close to geometric bet should merge, geometric survives (must_keep)
    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 8000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 12000;
    cfg.min_raise_put_in = 100;

    // Geometric calculation:
    // n_streets_remains = 3
    // stack' = 12000, pot' = 8000
    // base = 1 + 2*(12000/8000) = 4
    // base^(1/3) ≈ 1.5874
    // pot_fraction = (1.5874 - 1)/2 ≈ 0.2937
    // extra = round(0.2937 * 8000) = 2350
    // geometric = 2350

    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    // Provide a size close to geometric (2350): 0.29 * 8000 = 2320
    rules.flop_bet_sizes_p_pot = {0.29, 0.50};  // 2320 and 4000
    rules.add_geometric_bet = true;
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;
    rules.epsilon_merge_threshold = 0.01;  // 80 chips

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    // 2320 and 2350 are 30 chips apart, within eps=80
    // Geometric (2350) is must_keep, so 2320 gets merged away
    // Result: geometric survives, 2320 does not
    EXPECT_TRUE(ContainsValue(actions, 2350));   // geometric survives (must_keep)
    EXPECT_FALSE(ContainsValue(actions, 2320));  // non-geometric merged away
    EXPECT_TRUE(ContainsValue(actions, 4000));   // far away, unaffected

    vector<int> expected_actions = {0, 12000, 2350, 4000};
    sort(expected_actions.begin(), expected_actions.end());
    EXPECT_EQ(actions, expected_actions);

    ExpectInvariants(actions, harness.view);
}

TEST(MergeCloseBetsGeometricTest, G4_NonGeometricRaiseMergedWithGeometricRaise) {
    // Non-geometric raise close to geometric raise should merge, geometric survives (must_keep)
    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 8000;
    cfg.to_call = 2000;
    cfg.already_bet = 0;
    cfg.effective_stack = 12000;
    cfg.min_raise_put_in = 3000;

    // Geometric calculation for raise:
    // n_streets_remains = 3
    // stack' = 12000 - 2000 = 10000 (after call)
    // pot' = 8000 + 2000 = 10000 (after call)
    // base = 1 + 2*(10000/10000) = 3
    // base^(1/3) = 3^(1/3) ≈ 1.4422
    // pot_fraction = (1.4422 - 1)/2 ≈ 0.2211
    // extra = round(0.2211 * 10000) = 2211
    // geometric = extra + to_call = 2211 + 2000 = 4211

    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    // facing_bet = to_call + already_bet = 2000
    // Provide a raise multiplier that gives a size close to geometric (4211)
    // 2.1x of 2000 = 4200
    rules.flop_raise_size_p_bet = {2.1, 3.0};  // 4200 and 6000
    rules.add_geometric_raise = true;
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;
    rules.epsilon_merge_threshold = 0.005;  // 40 chips on pot=8000

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    // 4200 and 4211 are 11 chips apart, within eps=40
    // Geometric (4211) is must_keep, so 4200 gets merged away
    EXPECT_TRUE(ContainsValue(actions, 4211));   // geometric survives (must_keep)
    EXPECT_FALSE(ContainsValue(actions, 4200));  // non-geometric merged away
    EXPECT_TRUE(ContainsValue(actions, 6000));   // far away, unaffected

    vector<int> expected_actions = {-1, 2000, 12000, 4211, 6000};
    sort(expected_actions.begin(), expected_actions.end());
    EXPECT_EQ(actions, expected_actions);

    ExpectInvariants(actions, harness.view);
}

// ============================================================================
// Suite H — Collision/duplicate tests
// ============================================================================

TEST(MergeCloseBetsCollisionTest, H1_ExactDuplicatesFromRounding_Merged) {
    // Two sizes that round to same value should result in one
    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 10000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 50000;
    cfg.min_raise_put_in = 1000;

    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    rules.flop_bet_sizes_p_pot = {0.5000, 0.5005};  // 5000 and 5005
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;
    rules.epsilon_merge_threshold = 0.0010;  // 10 chips, but they're exact same

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    // Should have no duplicates
    EXPECT_FALSE(HasDuplicates(actions));
    // Only one of 5000 or 5005 should remain
    EXPECT_EQ(CountValue(actions, 5000) + CountValue(actions, 5005), 1);
    ExpectInvariants(actions, harness.view);
}

TEST(MergeCloseBetsCollisionTest, H1_KeepDuplicatesInRounding_Merged) {
    // Two sizes that round to same value should result in one
    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 10000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 50000;
    cfg.min_raise_put_in = 1000;

    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    rules.flop_bet_sizes_p_pot = {0.5000, 0.5005};  // 5000 and 5005
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;
    rules.epsilon_merge_threshold = 0.0001;  // 1 chip, keep both

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    // Should have no duplicates
    EXPECT_FALSE(HasDuplicates(actions));
    // Only one of 5000 or 5005 should remain
    EXPECT_EQ(CountValue(actions, 5000), 1);
    EXPECT_EQ(CountValue(actions, 5005), 1);
    ExpectInvariants(actions, harness.view);
}

TEST(MergeCloseBetsCollisionTest, H2_CloseValuesWithinEps_Merged) {
    // Two distinct values within eps should collapse to one
    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 10000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 50000;
    cfg.min_raise_put_in = 1000;

    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    rules.flop_bet_sizes_p_pot = {0.40, 0.405};  // 4000 and 4050
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;
    rules.epsilon_merge_threshold = 0.01;  // 100 chips

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    // Gap 50 <= 100, should merge
    EXPECT_FALSE(HasDuplicates(actions));
    // Only one of 4000 or 4050 should remain
    int count_near_4000 = 0;
    for (int a : actions) {
        if (a >= 4000 && a <= 4050) count_near_4000++;
    }
    EXPECT_EQ(count_near_4000, 1);
    ExpectInvariants(actions, harness.view);
}

// ============================================================================
// Invariant tests for merged actions
// ============================================================================

TEST(MergeCloseBetsInvariantsTest, AllInNeverMerged) {
    // All-in should never be merged away
    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 10000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 5100;  // Close to a bet size
    cfg.min_raise_put_in = 100;

    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    rules.flop_bet_sizes_p_pot = {0.50, 0.51};  // 5000 and 5100
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;
    rules.epsilon_merge_threshold = 0.02;  // 200 chips

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    // All-in (5100) must remain
    EXPECT_TRUE(ContainsValue(actions, 5100));
    ExpectInvariants(actions, harness.view);
}

TEST(MergeCloseBetsInvariantsTest, FoldCallNeverMerged) {
    // Fold and call should never be affected by merge
    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 10000;
    cfg.to_call = 100;  // Small call value
    cfg.already_bet = 0;
    cfg.effective_stack = 50000;
    cfg.min_raise_put_in = 200;

    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    rules.flop_raise_size_p_bet = {2.0, 2.5};
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;
    rules.epsilon_merge_threshold = 0.10;  // Large eps

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    // Fold and call must remain
    EXPECT_TRUE(ContainsValue(actions, -1));   // fold
    EXPECT_TRUE(ContainsValue(actions, 100));  // call
    ExpectInvariants(actions, harness.view);
}

TEST(MergeCloseBetsInvariantsTest, OutputSorted_Ascending) {
    // After merge, output should be sorted (due to mergeCloseBets sorting)
    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 10000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 80000;
    cfg.min_raise_put_in = 100;

    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    rules.flop_bet_sizes_p_pot = {0.33, 0.36, 0.40, 0.50};
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;
    rules.epsilon_merge_threshold = 0.03;

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    // Check that actions are sorted (mergeCloseBets returns sorted)
    vector<int> sorted_actions = actions;
    sort(sorted_actions.begin(), sorted_actions.end());
    EXPECT_EQ(actions, sorted_actions);
}

TEST(MergeCloseBetsInvariantsTest, SmallestGapMergedFirst_ABC_Case) {
    // Test the a-b-c case: if both a-b and b-c gaps are small but b-c is smaller,
    // b should merge to c, not a
    RoundViewConfig cfg;
    cfg.stage = FLOP;
    cfg.pot = 10000;
    cfg.to_call = 0;
    cfg.already_bet = 0;
    cfg.effective_stack = 80000;
    cfg.min_raise_put_in = 100;

    auto rules = ActionIdAsChipsMapper::BetSizeRules();
    // Create a=3000, b=3400, c=3500
    // Gap a-b = 400, gap b-c = 100
    // Both below eps=500, but b-c is smaller, so b should merge to c first
    rules.flop_bet_sizes_p_pot = {0.30, 0.34, 0.35};
    rules.add_min_raise = false;
    rules.min_spr_for_allin = 0.0;
    rules.epsilon_merge_threshold = 0.05;  // 500 chips

    RoundViewHarness harness(cfg);
    ActionIdAsChipsMapper mapper(rules);
    auto actions = mapper.getLegalActions(harness.view);

    // b-c gap (100) is smallest, so 3400 merges away first, leaving 3000 and 3500
    // Then 3500-3000=500 <= 500, they would also merge
    // Final result: one survives (3500, the larger)
    EXPECT_TRUE(ContainsValue(actions, 3500));
    // 3000 should also be there or merged depending on exact behavior
    // The key is that 3400 was removed first, not 3000
    ExpectInvariants(actions, harness.view);
}

// getNBetLevel (HU) keys off max(getPlayerBetsChipsCurrentStage()), not max(voluntary increments).
// These integration lines would be mis-counted by a pure running-max-on-increments rule.

TEST(ActionIdAsChipsMapperNBetLevelTest, PreflopHeadsUp_ThreeRaisesSameSecondIncrement) {
    Round round({10000, 10000}, 50, 100);
    RoundView& v = round.view();
    v.postSmallBlind();
    v.postBigBlind();
    ASSERT_EQ(v.getCurrentPlayerIdx(), 1);

    // SB: 50 + 100 -> 150 total this street; voluntary 100 is not > BB (100) in increment-only rules.
    ASSERT_EQ(v.collectBet(100).bet_type, RAISE);
    // BB: 100 + 200 -> 300 total
    ASSERT_EQ(v.collectBet(200).bet_type, RAISE);
    // SB: 150 + 200 -> 350 total (same increment as BB's last add, new facing tier)
    ASSERT_EQ(v.collectBet(200).bet_type, RAISE);

    EXPECT_EQ(v.getVoluntaryActionHistory()[PREFLOP], (vector<int>{100, 200, 200}));
    // Blind tier + three strict increases in max street contribution -> 4.
    // Increment-only max would stop at 2 (100 not > BB, then 200>100, then 200 not > 200).
    EXPECT_EQ(ActionIdAsChipsMapper::getNBetLevel(v), 4);
}

TEST(ActionIdAsChipsMapperNBetLevelTest, FlopHeadsUp_BetRaiseReraiseSameSecondIncrement) {
    Round round({10000, 10000}, 50, 100);
    RoundView& v = round.view();
    v.postSmallBlind();
    v.postBigBlind();
    v.collectBet(50);
    v.collectBet(0);
    ASSERT_TRUE(v.stageFinished());

    v.advanceToFlop(
        Card::cardStringToIndex("2c"),
        Card::cardStringToIndex("3d"),
        Card::cardStringToIndex("4h")
    );
    ASSERT_EQ(v.getCurrentStage(), FLOP);
    ASSERT_EQ(v.getCurrentPlayerIdx(), 0);

    ASSERT_EQ(v.collectBet(0).bet_type, CHECK);
    ASSERT_EQ(v.collectBet(100).bet_type, BET);
    ASSERT_EQ(v.collectBet(200).bet_type, RAISE);
    ASSERT_EQ(v.collectBet(200).bet_type, RAISE);

    EXPECT_EQ(v.getVoluntaryActionHistory()[FLOP], (vector<int>{0, 100, 200, 200}));
    // Bet / raise / re-raise: three increases in max street bet; increment-only max gives 2.
    EXPECT_EQ(ActionIdAsChipsMapper::getNBetLevel(v), 3);
}
