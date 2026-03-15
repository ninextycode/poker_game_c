#include <gtest/gtest.h>
#include "round_view/round_infoset.h"

using namespace std;

namespace {
struct InfoSetData {
    Hand hand;
    vector<uint8_t> community_cards;
    vector<int> starting_stacks;
    vector<int> current_stacks;
    RoundActions action_history;
};

InfoSetData makeInfoSetData(int n_players) {
    InfoSetData data;
    data.hand = Hand({12, 25});
    data.community_cards = {1, 2, 3};
    data.starting_stacks = vector<int>(n_players, 100);
    data.current_stacks = vector<int>(n_players, 90);
    data.action_history = initialRoundActions();
    return data;
}

RoundInfoSet makeInfoSet(const InfoSetData& data) {
    return RoundInfoSet(
        data.hand,
        data.community_cards,
        data.starting_stacks,
        data.current_stacks,
        data.action_history
    );
}
} // namespace

TEST(RoundInfoSetHashTest, IdenticalInfoSetsProduceSameHash) {
    InfoSetData data = makeInfoSetData(2);
    RoundInfoSet a = makeInfoSet(data);
    RoundInfoSet b = makeInfoSet(data);
    InfoSetIdRep hasher;
    EXPECT_EQ(hasher(a), hasher(b));
}

TEST(RoundInfoSetHashTest, HandChangeAffectsHash) {
    InfoSetData data = makeInfoSetData(2);
    RoundInfoSet a = makeInfoSet(data);
    data.hand[1] = 30;
    RoundInfoSet b = makeInfoSet(data);
    InfoSetIdRep hasher;
    EXPECT_NE(hasher(a), hasher(b));
}

TEST(RoundInfoSetHashTest, ActionHistoryChangeAffectsHash) {
    InfoSetData data = makeInfoSetData(2);
    RoundInfoSet a = makeInfoSet(data);
    data.action_history[2].push_back(42);
    RoundInfoSet b = makeInfoSet(data);
    InfoSetIdRep hasher;
    EXPECT_NE(hasher(a), hasher(b));
}

TEST(RoundInfoSetHashTest, CommunityCardsChangeAffectsHash) {
    InfoSetData data = makeInfoSetData(2);
    RoundInfoSet a = makeInfoSet(data);
    data.community_cards[1] = 9;
    RoundInfoSet b = makeInfoSet(data);
    InfoSetIdRep hasher;
    EXPECT_NE(hasher(a), hasher(b));
}

TEST(RoundInfoSetHashTest, StartingStacksChangeAffectsHash) {
    InfoSetData data = makeInfoSetData(2);
    RoundInfoSet a = makeInfoSet(data);
    data.starting_stacks[0] += 5;
    RoundInfoSet b = makeInfoSet(data);
    InfoSetIdRep hasher;
    EXPECT_NE(hasher(a), hasher(b));
}

TEST(RoundInfoSetHashTest, CurrentStacksChangeAffectsHash) {
    InfoSetData data = makeInfoSetData(2);
    RoundInfoSet a = makeInfoSet(data);
    data.current_stacks[1] -= 3;
    RoundInfoSet b = makeInfoSet(data);
    InfoSetIdRep hasher;
    EXPECT_NE(hasher(a), hasher(b));
}

// RoundActions is the same regardless of player count, but different-sized
// stacks vectors still differentiate the number of players in the hash.
TEST(RoundInfoSetHashTest, PlayerCountChangeAffectsHash) {
    RoundInfoSet a = makeInfoSet(makeInfoSetData(2));
    RoundInfoSet b = makeInfoSet(makeInfoSetData(3));
    InfoSetIdRep hasher;
    EXPECT_NE(hasher(a), hasher(b));
}
