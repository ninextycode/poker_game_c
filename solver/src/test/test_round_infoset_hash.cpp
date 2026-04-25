#include <gtest/gtest.h>
#include "round_view/round_infoset.h"

using namespace std;

namespace {
struct InfoSetData {
    Hand hand;
    vector<uint8_t> community_cards;
    RoundActions action_history;
};

InfoSetData makeInfoSetData() {
    InfoSetData data;
    data.hand = Hand::fromArray({12, 25});
    data.community_cards = {1, 2, 3};
    data.action_history = initialRoundActions();
    return data;
}

RoundInfoSet makeInfoSet(const InfoSetData& data) {
    return RoundInfoSet(data.hand, data.community_cards, data.action_history);
}
} // namespace

TEST(RoundInfoSetHashTest, IdenticalInfoSetsProduceSameHash) {
    InfoSetData data = makeInfoSetData();
    RoundInfoSet a = makeInfoSet(data);
    RoundInfoSet b = makeInfoSet(data);
    InfoSetIdRep hasher;
    EXPECT_EQ(hasher(a), hasher(b));
}

TEST(RoundInfoSetHashTest, HandChangeAffectsHash) {
    InfoSetData data = makeInfoSetData();
    RoundInfoSet a = makeInfoSet(data);
    data.hand[1] = 30;
    RoundInfoSet b = makeInfoSet(data);
    InfoSetIdRep hasher;
    EXPECT_NE(hasher(a), hasher(b));
}

TEST(RoundInfoSetHashTest, ActionHistoryChangeAffectsHash) {
    InfoSetData data = makeInfoSetData();
    RoundInfoSet a = makeInfoSet(data);
    data.action_history[2].push_back(42);
    RoundInfoSet b = makeInfoSet(data);
    InfoSetIdRep hasher;
    EXPECT_NE(hasher(a), hasher(b));
}

TEST(RoundInfoSetHashTest, CommunityCardsChangeAffectsHash) {
    InfoSetData data = makeInfoSetData();
    RoundInfoSet a = makeInfoSet(data);
    data.community_cards[1] = 9;
    RoundInfoSet b = makeInfoSet(data);
    InfoSetIdRep hasher;
    EXPECT_NE(hasher(a), hasher(b));
}
