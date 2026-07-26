#include "hand_data/card.h"
#include "round_view/canonical_form_cards.h"

#include <gtest/gtest.h>
#include <array>
#include <vector>

using namespace std;

namespace {

using FT = CanonicalFormCards::CanonicalFormType;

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

vector<uint8_t> holeOnly() {
    return {
        Card::cardStringToIndex("7h"),
        Card::cardStringToIndex("2d"),
    };
}

void expectFastPathMatchesBlockLoop(
    const vector<uint8_t>& layout,
    FT form_type
) {
    const span<const uint8_t> cards = layout;
    const HandAndCommunityCards block_loop =
        CanonicalFormCards::cardsToCanonicalFormGenericBlockLoop(cards, form_type);
    const HandAndCommunityCards fast_path = form_type == FT::STAGE_INDEPENDENT
        ? CanonicalFormCards::cardsToCanonicalFormStageIndependent(cards)
        : CanonicalFormCards::cardsToCanonicalFormStageDependent(cards);

    ASSERT_EQ(block_loop.size(), fast_path.size());
    for (size_t i = 0; i < block_loop.size(); ++i) {
        EXPECT_EQ(block_loop[i], fast_path[i])
            << " i=" << i
            << " form=" << static_cast<int>(form_type)
            << " n=" << layout.size();
    }
}

}  // namespace

TEST(CanonicalFormFastPath, StageIndependentMatchesBlockLoop) {
    expectFastPathMatchesBlockLoop(holeOnly(), FT::STAGE_INDEPENDENT);
    expectFastPathMatchesBlockLoop(holeAndFlopCards(), FT::STAGE_INDEPENDENT);
    expectFastPathMatchesBlockLoop(holeThroughTurnCards(), FT::STAGE_INDEPENDENT);
    expectFastPathMatchesBlockLoop(holeThroughRiverCards(), FT::STAGE_INDEPENDENT);
}

TEST(CanonicalFormFastPath, StageDependentMatchesBlockLoop) {
    expectFastPathMatchesBlockLoop(holeOnly(), FT::STAGE_DEPENDENT);
    expectFastPathMatchesBlockLoop(holeAndFlopCards(), FT::STAGE_DEPENDENT);
    expectFastPathMatchesBlockLoop(holeThroughTurnCards(), FT::STAGE_DEPENDENT);
    expectFastPathMatchesBlockLoop(holeThroughRiverCards(), FT::STAGE_DEPENDENT);
}

TEST(CanonicalFormFastPath, ProductionEntryMatchesFastPath) {
    const vector<uint8_t> layout = holeThroughRiverCards();
    const span<const uint8_t> cards = layout;

    EXPECT_EQ(
        CanonicalFormCards::cardsToCanonicalForm(cards, FT::STAGE_INDEPENDENT),
        CanonicalFormCards::cardsToCanonicalFormStageIndependent(cards)
    );
    EXPECT_EQ(
        CanonicalFormCards::cardsToCanonicalForm(cards, FT::STAGE_DEPENDENT),
        CanonicalFormCards::cardsToCanonicalFormStageDependent(cards)
    );
}
