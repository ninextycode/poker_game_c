#include "hand_data/card.h"
#include "round_view/canonical_form_cards.h"
#include <gtest/gtest.h>
#include <array>
#include <vector>

using namespace std;

namespace {

vector<uint8_t> holeAndFlopCards() {
    return {
        Card::cardStringToIndex("As"),
        Card::cardStringToIndex("Kh"),
        Card::cardStringToIndex("Qd"),
        Card::cardStringToIndex("Jc"),
        Card::cardStringToIndex("Ts"),
    };
}

vector<uint8_t> holeThroughTurnCards() {
    vector<uint8_t> v = holeAndFlopCards();
    v.push_back(Card::cardStringToIndex("2h"));
    return v;
}

vector<uint8_t> holeThroughRiverCards() {
    vector<uint8_t> v = holeThroughTurnCards();
    v.push_back(Card::cardStringToIndex("3c"));
    return v;
}

void expectRoundTrip(const vector<uint8_t>& layout, CanonicalFormCards::CanonicalFormType form) {
    const HandAndCommunityCards canon = CanonicalFormCards::cardsToCanonicalForm(layout, form);
    const size_t n = canon.size();
    ASSERT_GE(n, 2u);
    const uint64_t id = CanonicalFormCards::getCardsFormId(canon.data(), n);
    vector<uint8_t> back = CanonicalFormCards::getCardsById(id, n);
    ASSERT_EQ(back.size(), n);
    for (size_t i = 0; i < n; ++i) {
        EXPECT_EQ(back[i], canon[i]) << " i=" << i << " form=" << static_cast<int>(form);
    }
}

}  // namespace

TEST(CanonicalFormIdRoundTrip, StageDependentSizes567) {
    expectRoundTrip(holeAndFlopCards(), CanonicalFormCards::CanonicalFormType::STAGE_DEPENDENT);
    expectRoundTrip(holeThroughTurnCards(), CanonicalFormCards::CanonicalFormType::STAGE_DEPENDENT);
    expectRoundTrip(holeThroughRiverCards(), CanonicalFormCards::CanonicalFormType::STAGE_DEPENDENT);
}

TEST(CanonicalFormIdRoundTrip, StageIndependentSizes567) {
    expectRoundTrip(holeAndFlopCards(), CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT);
    expectRoundTrip(holeThroughTurnCards(), CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT);
    expectRoundTrip(holeThroughRiverCards(), CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT);
}

TEST(CanonicalFormSpanOverload, HandsAndBoardAcceptsArrayInputs) {
    const Hand hand_0 = Hand(
        Card::cardStringToIndex("As"), Card::cardStringToIndex("Kh")
    );
    const Hand hand_1 = Hand(
        Card::cardStringToIndex("Qd"), Card::cardStringToIndex("Jc")
    );
    const Hand hands_arr[2] = {hand_0, hand_1};

    const array<uint8_t, 3> board = {{
        Card::cardStringToIndex("2h"),
        Card::cardStringToIndex("3d"),
        Card::cardStringToIndex("4c"),
    }};

    const auto canon = CanonicalFormCards::handsAndBoardToCanonical(
        span<const Hand>(hands_arr),
        span<const uint8_t>(board),
        CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT
    );

    EXPECT_GT(canon.form_id, 0u);
    EXPECT_EQ(canon.community_cards.size(), 3u);
    ASSERT_EQ(canon.hands.size(), 2u);
}

TEST(CanonicalFormSpanOverload, CardsToCanonicalFormAcceptsSpan) {
    const vector<uint8_t> layout = holeThroughTurnCards();
    const auto canon = CanonicalFormCards::cardsToCanonicalForm(
        span<const uint8_t>(layout),
        CanonicalFormCards::CanonicalFormType::STAGE_DEPENDENT
    );
    EXPECT_EQ(canon.size(), layout.size());
}
