#include "hand_data/stage.h"
#include "round_view/action_history.h"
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

shared_ptr<HollowRoundNode> makeTerminalNode() {
    return make_shared<HollowTerminalNodeFold>(vector<double>{1.0, -1.0});
}

shared_ptr<HollowActionNode> makeActionNode(
    const RoundActions& history,
    vector<shared_ptr<HollowRoundNode>> children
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

TEST(HollowTreeValidateTest, AcceptsTreeWhereEveryActionNodeHasChildren) {
    RoundActions history = makeHistory();
    auto inner = makeActionNode(history, {makeTerminalNode()});
    auto root = makeActionNode(history, {inner, makeTerminalNode()});

    EXPECT_NO_THROW(validateHollowTree(*root));
}

TEST(HollowTreeValidateTest, RejectsChildlessRoot) {
    auto root = makeActionNode(makeHistory(), {});

    EXPECT_THROW(validateHollowTree(*root), logic_error);
}

TEST(HollowTreeValidateTest, RejectsChildlessActionNodeDeeperInTheTree) {
    RoundActions history = makeHistory();
    auto childless = makeActionNode(history, {});
    auto inner = makeActionNode(history, {childless, makeTerminalNode()});
    auto root = makeActionNode(history, {inner, makeTerminalNode()});

    EXPECT_THROW(validateHollowTree(*root), logic_error);
}
