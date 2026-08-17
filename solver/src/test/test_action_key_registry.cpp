#include "hand_data/stage.h"
#include "round_view/action_history.h"
#include "solver/straregy_key/action_history_key.h"
#include "solver/straregy_key/action_key_registry.h"
#include "solver/hollow_node/hollow_round_node.h"

#include <gtest/gtest.h>

using namespace std;

namespace {

RoundActions makeHistory() {
    RoundActions actions;
    actions[PREFLOP] = {100, -1, 200};
    actions[FLOP] = {0, 150};
    return actions;
}

shared_ptr<HollowActionNode> makeActionNode(
    const RoundActions& history,
    vector<shared_ptr<HollowRoundNode>> children = {}
) {
    vector<int> child_actions(children.size(), 0);
    return make_shared<HollowActionNode>(
        Stage::FLOP,
        0,
        history,
        nullptr,
        child_actions,
        std::move(children)
    );
}

}  // namespace

TEST(ActionKeyRegistryTest, EqualActionKeysShareId) {
    RoundActions history = makeHistory();
    auto child = makeActionNode(history);
    auto root = makeActionNode(history, {child});

    ActionKeyRegistry registry = ActionKeyRegistry::traverseTreeAssignIds(*root);

    EXPECT_EQ(root->getActionKeyId(), child->getActionKeyId());
    EXPECT_EQ(registry.size(), 1u);
}

TEST(ActionKeyRegistryTest, DistinctActionKeysGetDistinctIds) {
    RoundActions root_history = makeHistory();
    RoundActions child_history = makeHistory();
    child_history[FLOP].push_back(300);

    auto child = makeActionNode(child_history);
    auto root = makeActionNode(root_history, {child});

    ActionKeyRegistry registry = ActionKeyRegistry::traverseTreeAssignIds(*root);

    EXPECT_NE(root->getActionKeyId(), child->getActionKeyId());
    EXPECT_EQ(registry.size(), 2u);
    EXPECT_EQ(registry.getActionHistoryKey(root->getActionKeyId()).getActionHistory(), root_history);
}
