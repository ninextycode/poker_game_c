#include "hand_data/card.h"
#include "round_view/canonical_form_cards.h"
#include <gtest/gtest.h>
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
    vector<uint8_t> canon = CanonicalFormCards::cardsToCanonicalForm(layout, form);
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
