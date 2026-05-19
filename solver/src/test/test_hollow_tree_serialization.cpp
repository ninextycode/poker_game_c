#include "solver/game_node/action_id_as_chips_rules.h"
#include "solver/hollow_node/hollow_round_node.h"
#include "solver/hollow_node/hollow_tree_builder.h"
#include "solver/game_node/round_node.h"
#include "solver/serialization/serialization_utils.h"

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <gtest/gtest.h>
#include <memory>
#include <stdexcept>
#include <string>

using namespace std;
namespace fs = std::filesystem;

namespace {

ActionIdAsChipsMapper::BetSizeRules makeBetSizeRules() {
    ActionIdAsChipsMapper::BetSizeRules rules;
    rules.preflop_bet_sizes_bb = {3.0};
    rules.flop_bet_sizes_p_pot = {0.33, 0.75};
    rules.turn_bet_sizes_p_pot = {0.66, 1.25};
    rules.river_bet_sizes_p_pot = {0.66, 1.25};

    rules.preflop_raise_size_p_bet = {3.0};
    rules.flop_raise_size_p_bet = {3.0};
    rules.turn_raise_size_p_bet = {3.0};
    rules.river_raise_size_p_bet = {3.0};

    rules.epsilon_merge_threshold = 0.05;
    rules.min_spr_for_allin = 0.4;
    rules.add_geometric_bet = true;
    rules.add_geometric_raise = false;
    rules.add_min_raise = false;

    rules.max_preflop_n_bet = 4;
    rules.max_flop_n_raise = 2;
    rules.max_turn_n_raise = 2;
    rules.max_river_n_raise = 2;

    return rules;
}

shared_ptr<HollowActionNode> buildTree(int n_players, double starting_stack_bb) {
    auto root = make_shared<RoundNode>(
        starting_stack_bb, n_players,
        make_shared<ActionIdAsChipsMapper>(makeBetSizeRules())
    );

    shared_ptr<ClusterCardsKeyStore> cards_key_store(nullptr);
    shared_ptr<PlayerEquityStore> player_equity_store(nullptr);

    HollowTreeBuilder builder;
    return builder.build(root, cards_key_store, player_equity_store);
}

void countHollowTreeNodes(
    const shared_ptr<HollowRoundNode>& root,
    uint64_t& action_count,
    uint64_t& terminal_count
) {
    if (!root) {
        return;
    }
    switch (root->getTypeTag()) {
    case HollowActionNode::TYPE_TAG:
        ++action_count;
        for (const auto& child : static_pointer_cast<HollowActionNode>(root)->getChildren()) {
            countHollowTreeNodes(child, action_count, terminal_count);
        }
        return;
    case HollowTerminalNodeFold::TYPE_TAG:
    case HollowTerminalNodePotEquity::TYPE_TAG:
        ++terminal_count;
        return;
    default:
        throw logic_error("countHollowTreeNodes: unknown getTypeTag");
    }
}

bool compareGameHeader(
    int n_players,
    int starting_stack_bb,
    const ActionIdAsChipsMapper::BetSizeRules& rules,
    const GameHeader& h
) {
    return h.n_players == n_players && h.starting_stack_bb == starting_stack_bb
        && h.bet_size_rules == rules;
}

bool compareMetadata(
    int n_players,
    int starting_stack_bb,
    const ActionIdAsChipsMapper::BetSizeRules& rules,
    const GameTreeData& data
) {
    return data.game_header.n_players == n_players 
        && data.game_header.starting_stack_bb == starting_stack_bb
        && data.game_header.bet_size_rules == rules;
}

string tempTreeFilePath() {
    static atomic<int> seq{0};
    const int n = seq.fetch_add(1, memory_order_relaxed);
    return (fs::temp_directory_path() / ("hollow_tree_serialization_gtest_" + to_string(n) + ".bin"))
        .string();
}

} // namespace

TEST(HollowTreeSerialization, FullTreeRoundTrip) {
    constexpr int n_players = 3;
    constexpr int starting_stack_bb = 25;
    const auto rules = makeBetSizeRules();
    const string filename = tempTreeFilePath();

    auto root = buildTree(n_players, starting_stack_bb);

    const uint64_t num_nodes = SerializationUtils::writeTreeToFile(
        filename, n_players, starting_stack_bb, rules, root
    );
    EXPECT_GT(num_nodes, 0u);

    const GameTreeData data = SerializationUtils::readTreeFromFile(filename);

    EXPECT_TRUE(compareMetadata(n_players, starting_stack_bb, rules, data))
        << "metadata after readTreeFromFile";
    ASSERT_NE(data.root, nullptr);

    uint64_t action_count = 0;
    uint64_t terminal_count = 0;
    ASSERT_TRUE(HollowRoundNode::hollowNodeEqual(*root, *data.root));
    countHollowTreeNodes(root, action_count, terminal_count);
    EXPECT_GT(action_count, 0u);
    EXPECT_GT(terminal_count, 0u);

    error_code ec;
    fs::remove(filename, ec);
}

TEST(HollowTreeSerialization, NullRootMetadataRoundTrip) {
    constexpr int n_players = 3;
    constexpr int starting_stack_bb = 25;
    const auto rules = makeBetSizeRules();
    const string filename = tempTreeFilePath();

    SerializationUtils::writeTreeToFile(
        filename, n_players, starting_stack_bb, rules, nullptr
    );

    const GameTreeData data = SerializationUtils::readTreeFromFile(filename);

    EXPECT_TRUE(compareMetadata(n_players, starting_stack_bb, rules, data));
    EXPECT_EQ(data.root, nullptr);

    error_code ec;
    fs::remove(filename, ec);
}

TEST(HollowTreeSerialization, ReadGameHeaderOnly) {
    constexpr int n_players = 3;
    constexpr int starting_stack_bb = 25;
    const auto rules = makeBetSizeRules();
    const string filename = tempTreeFilePath();

    SerializationUtils::writeTreeToFile(
        filename, n_players, starting_stack_bb, rules, nullptr
    );

    const GameHeader header = SerializationUtils::readGameHeader(filename);

    EXPECT_TRUE(compareGameHeader(n_players, starting_stack_bb, rules, header));

    error_code ec;
    fs::remove(filename, ec);
}
