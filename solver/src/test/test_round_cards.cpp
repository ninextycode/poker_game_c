#include <gtest/gtest.h>

#include "community_cards.h"
#include "hand_data/card.h"
#include "hand_data/stage.h"
#include "round_view/canonical_form_cards.h"
#include "solver/round_cards/round_cards.h"

#include <array>
#include <stdexcept>
#include <vector>

using namespace std;

namespace {

HandAndCommunityCards playerLayoutAtStage(const RoundCards& rc, Stage stage, int player_idx) {
    const Hand& hand = rc.getPlayerHand(player_idx);
    const CommunityCards board = rc.getCommunityCards(stage);
    HandAndCommunityCards layout(2 + board.size());
    layout.data()[0] = hand[0];
    layout.data()[1] = hand[1];
    copy(board.span().begin(), board.span().end(), layout.data() + 2);
    return layout;
}

void expectHandMatchesCanonicalPreflop(const RoundCards& rc, int player_idx) {
    const HandAndCommunityCards cards = playerLayoutAtStage(rc, Stage::PREFLOP, player_idx);
    const HandAndCommunityCards ref = CanonicalFormCards::cardsToCanonicalForm(
        cards.span(),
        CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT
    );
    ASSERT_EQ(ref.size(), 2u);
    const HandAndCommunityCards& h = rc.getStageIndepCanonicalCards(Stage::PREFLOP, player_idx);
    ASSERT_EQ(h.size(), 2u);
    EXPECT_EQ(h[0], ref[0]);
    EXPECT_EQ(h[1], ref[1]);
}

void expectFlopCanonicals(const RoundCards& rc, int player_idx) {
    const HandAndCommunityCards cards_flop_stage = playerLayoutAtStage(rc, Stage::FLOP, player_idx);
    const HandAndCommunityCards ref_indep = CanonicalFormCards::cardsToCanonicalForm(
        cards_flop_stage.span(),
        CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT
    );
    const HandAndCommunityCards ref_dep = CanonicalFormCards::cardsToCanonicalForm(
        cards_flop_stage.span(),
        CanonicalFormCards::CanonicalFormType::STAGE_DEPENDENT
    );
    ASSERT_EQ(ref_indep.size(), 5u);
    ASSERT_EQ(ref_dep.size(), 5u);

    const HandAndCommunityCards& st_indep = rc.getStageIndepCanonicalCards(Stage::FLOP, player_idx);
    const HandAndCommunityCards& st_dep = rc.getStageDepCanonicalCards(Stage::FLOP, player_idx);
    for (int i = 0; i < 5; ++i) {
        EXPECT_EQ(st_indep[i], ref_indep[i]) << " flop indep idx " << i;
        EXPECT_EQ(st_dep[i], ref_dep[i]) << " flop dep idx " << i;
    }
}

void expectTurnCanonicals(const RoundCards& rc, int player_idx) {
    const HandAndCommunityCards cards_turn_stage = playerLayoutAtStage(rc, Stage::TURN, player_idx);
    const HandAndCommunityCards ref_indep = CanonicalFormCards::cardsToCanonicalForm(
        cards_turn_stage.span(),
        CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT
    );
    const HandAndCommunityCards ref_dep = CanonicalFormCards::cardsToCanonicalForm(
        cards_turn_stage.span(),
        CanonicalFormCards::CanonicalFormType::STAGE_DEPENDENT
    );
    ASSERT_EQ(ref_indep.size(), 6u);
    ASSERT_EQ(ref_dep.size(), 6u);

    const HandAndCommunityCards& st_indep = rc.getStageIndepCanonicalCards(Stage::TURN, player_idx);
    const HandAndCommunityCards& st_dep = rc.getStageDepCanonicalCards(Stage::TURN, player_idx);
    for (int i = 0; i < 6; ++i) {
        EXPECT_EQ(st_indep[i], ref_indep[i]) << " turn indep idx " << i;
        EXPECT_EQ(st_dep[i], ref_dep[i]) << " turn dep idx " << i;
    }
}

void expectRiverCanonicals(const RoundCards& rc, int player_idx) {
    const HandAndCommunityCards cards_river_stage = playerLayoutAtStage(rc, Stage::RIVER, player_idx);
    const HandAndCommunityCards ref_indep = CanonicalFormCards::cardsToCanonicalForm(
        cards_river_stage.span(),
        CanonicalFormCards::CanonicalFormType::STAGE_INDEPENDENT
    );
    const HandAndCommunityCards ref_dep = CanonicalFormCards::cardsToCanonicalForm(
        cards_river_stage.span(),
        CanonicalFormCards::CanonicalFormType::STAGE_DEPENDENT
    );
    ASSERT_EQ(ref_indep.size(), 7u);
    ASSERT_EQ(ref_dep.size(), 7u);

    const HandAndCommunityCards& st_indep = rc.getStageIndepCanonicalCards(Stage::RIVER, player_idx);
    const HandAndCommunityCards& st_dep = rc.getStageDepCanonicalCards(Stage::RIVER, player_idx);
    for (int i = 0; i < 7; ++i) {
        EXPECT_EQ(st_indep[i], ref_indep[i]) << " river indep idx " << i;
        EXPECT_EQ(st_dep[i], ref_dep[i]) << " river dep idx " << i;
    }
}

void expectFlopCanonicalsUnset(const RoundCards& rc, int player_idx) {
    for (int i = 0; i < 5; ++i) {
        EXPECT_EQ(rc.getStageIndepCanonicalCards(Stage::FLOP, player_idx)[static_cast<size_t>(i)], Card::NOT_SET)
            << " flop indep idx " << i;
        EXPECT_EQ(rc.getStageDepCanonicalCards(Stage::FLOP, player_idx)[static_cast<size_t>(i)], Card::NOT_SET)
            << " flop dep idx " << i;
    }
}

void expectTurnCanonicalsUnset(const RoundCards& rc, int player_idx) {
    for (int i = 0; i < 6; ++i) {
        EXPECT_EQ(rc.getStageIndepCanonicalCards(Stage::TURN, player_idx)[static_cast<size_t>(i)], Card::NOT_SET)
            << " turn indep idx " << i;
        EXPECT_EQ(rc.getStageDepCanonicalCards(Stage::TURN, player_idx)[static_cast<size_t>(i)], Card::NOT_SET)
            << " turn dep idx " << i;
    }
}

void expectRiverCanonicalsUnset(const RoundCards& rc, int player_idx) {
    for (int i = 0; i < 7; ++i) {
        EXPECT_EQ(rc.getStageIndepCanonicalCards(Stage::RIVER, player_idx)[static_cast<size_t>(i)], Card::NOT_SET)
            << " river indep idx " << i;
        EXPECT_EQ(rc.getStageDepCanonicalCards(Stage::RIVER, player_idx)[static_cast<size_t>(i)], Card::NOT_SET)
            << " river dep idx " << i;
    }
}

} // namespace

TEST(RoundCardsCanonicalTest, UpdateCardsMatchesDirectCanonicalComputation) {
    constexpr int n = 2;
    RoundCards rc(n);

    const uint8_t h0a = Card::cardStringToIndex("As");
    const uint8_t h0b = Card::cardStringToIndex("Kd");
    const uint8_t h1a = Card::cardStringToIndex("2c");
    const uint8_t h1b = Card::cardStringToIndex("3d");

    vector<uint8_t> board(5);
    board[0] = Card::cardStringToIndex("4h");
    board[1] = Card::cardStringToIndex("5s");
    board[2] = Card::cardStringToIndex("6c");
    board[3] = Card::cardStringToIndex("7h");
    board[4] = Card::cardStringToIndex("9d");

    rc.updateCards(
        vector<Hand>{{h0a, h0b}, {h1a, h1b}},
        board
    );

    for (int p = 0; p < n; ++p) {
        expectHandMatchesCanonicalPreflop(rc, p);
        expectFlopCanonicals(rc, p);
        expectTurnCanonicals(rc, p);
        expectRiverCanonicals(rc, p);
    }
}

TEST(RoundCardsCanonicalTest, FlopBeforeHandsThenTurnRiverCascade) {
    constexpr int n = 2;
    RoundCards rc(n);

    const array<uint8_t, 3> flop{
        Card::cardStringToIndex("Jh"),
        Card::cardStringToIndex("Tc"),
        Card::cardStringToIndex("2s"),
    };
    rc.setFlop(flop);

    rc.setAliveHands(
        vector<Hand>{
            {Card::cardStringToIndex("Ah"), Card::cardStringToIndex("Qd")},
            {Card::cardStringToIndex("7c"), Card::cardStringToIndex("8d")},
        }
    );

    const uint8_t turn = Card::cardStringToIndex("3h");
    rc.setTurn(turn);

    const uint8_t river = Card::cardStringToIndex("4d");
    rc.setRiver(river);

    for (int p = 0; p < n; ++p) {
        expectHandMatchesCanonicalPreflop(rc, p);
        expectFlopCanonicals(rc, p);
        expectTurnCanonicals(rc, p);
        expectRiverCanonicals(rc, p);
    }
}

TEST(RoundCardsCanonicalTest, ChangingHandsRecomputesPostflopCanonicals) {
    constexpr int n = 2;
    RoundCards rc(n);

    vector<uint8_t> board(5);
    board[0] = Card::cardStringToIndex("Kh");
    board[1] = Card::cardStringToIndex("Qd");
    board[2] = Card::cardStringToIndex("2c");
    board[3] = Card::cardStringToIndex("3h");
    board[4] = Card::cardStringToIndex("4s");

    rc.updateCards(
        vector<Hand>{
            {Card::cardStringToIndex("As"), Card::cardStringToIndex("Ac")},
            {Card::cardStringToIndex("7h"), Card::cardStringToIndex("8h")},
        },
        board
    );

    expectFlopCanonicals(rc, 0);

    rc.setAliveHands(
        vector<Hand>{
            {Card::cardStringToIndex("Td"), Card::cardStringToIndex("Tc")},
            {Card::cardStringToIndex("7h"), Card::cardStringToIndex("8h")},
        }
    );

    for (int p = 0; p < n; ++p) {
        expectHandMatchesCanonicalPreflop(rc, p);
        expectFlopCanonicals(rc, p);
        expectTurnCanonicals(rc, p);
        expectRiverCanonicals(rc, p);
    }
}

TEST(RoundCardsCanonicalTest, SetFlopKeepNextStagesFalseClearsTurnRiverAndCanonicals) {
    constexpr int n = 2;
    RoundCards rc(n);

    vector<uint8_t> board(5);
    board[0] = Card::cardStringToIndex("2h");
    board[1] = Card::cardStringToIndex("3s");
    board[2] = Card::cardStringToIndex("4c");
    board[3] = Card::cardStringToIndex("5d");
    board[4] = Card::cardStringToIndex("6h");

    rc.updateCards(
        vector<Hand>{
            {Card::cardStringToIndex("As"), Card::cardStringToIndex("Kd")},
            {Card::cardStringToIndex("7c"), Card::cardStringToIndex("8d")},
        },
        board
    );

    EXPECT_TRUE(rc.isTurnSet());
    EXPECT_TRUE(rc.isRiverSet());
    for (int p = 0; p < n; ++p) {
        expectTurnCanonicals(rc, p);
        expectRiverCanonicals(rc, p);
    }

    const array<uint8_t, 3> new_flop{
        Card::cardStringToIndex("Tc"),
        Card::cardStringToIndex("9d"),
        Card::cardStringToIndex("Jh"),
    };
    rc.setFlop(new_flop, false);

    EXPECT_TRUE(rc.isFlopSet());
    EXPECT_FALSE(rc.isTurnSet());
    EXPECT_FALSE(rc.isRiverSet());
    EXPECT_EQ(rc.getCommunityCards()[3], Card::NOT_SET);
    EXPECT_EQ(rc.getCommunityCards()[4], Card::NOT_SET);

    for (int p = 0; p < n; ++p) {
        EXPECT_TRUE(rc.cardsSetUpToStage(Stage::FLOP, p));
        EXPECT_FALSE(rc.cardsSetUpToStage(Stage::TURN, p));
        expectFlopCanonicals(rc, p);
        expectTurnCanonicalsUnset(rc, p);
        expectRiverCanonicalsUnset(rc, p);
    }
}

TEST(RoundCardsCanonicalTest, SetTurnKeepNextStagesFalseClearsRiverAndCanonicals) {
    constexpr int n = 2;
    RoundCards rc(n);

    vector<uint8_t> board(5);
    board[0] = Card::cardStringToIndex("2h");
    board[1] = Card::cardStringToIndex("3s");
    board[2] = Card::cardStringToIndex("4c");
    board[3] = Card::cardStringToIndex("5d");
    board[4] = Card::cardStringToIndex("6h");

    rc.updateCards(
        vector<Hand>{
            {Card::cardStringToIndex("As"), Card::cardStringToIndex("Kd")},
            {Card::cardStringToIndex("7c"), Card::cardStringToIndex("8d")},
        },
        board
    );

    const uint8_t new_turn = Card::cardStringToIndex("Qc");
    rc.setTurn(new_turn, false);

    EXPECT_TRUE(rc.isTurnSet());
    EXPECT_FALSE(rc.isRiverSet());
    EXPECT_EQ(rc.getCommunityCards()[4], Card::NOT_SET);

    for (int p = 0; p < n; ++p) {
        EXPECT_TRUE(rc.cardsSetUpToStage(Stage::TURN, p));
        EXPECT_FALSE(rc.cardsSetUpToStage(Stage::RIVER, p));
        expectTurnCanonicals(rc, p);
        expectRiverCanonicalsUnset(rc, p);
    }
}

TEST(RoundCardsCanonicalTest, ResetClearsHandsBoardAndCanonicals) {
    RoundCards rc(2);
    vector<uint8_t> board(5);
    board[0] = Card::cardStringToIndex("2h");
    board[1] = Card::cardStringToIndex("3s");
    board[2] = Card::cardStringToIndex("4c");
    board[3] = Card::cardStringToIndex("5d");
    board[4] = Card::cardStringToIndex("6h");

    rc.updateCards(
        vector<Hand>{
            {Card::cardStringToIndex("As"), Card::cardStringToIndex("Kd")},
            {Card::cardStringToIndex("7c"), Card::cardStringToIndex("8d")},
        },
        board
    );

    rc.reset();

    EXPECT_FALSE(rc.areHandsSet());
    EXPECT_FALSE(rc.isFlopSet());
    EXPECT_FALSE(rc.isTurnSet());
    EXPECT_FALSE(rc.isRiverSet());

    for (int p = 0; p < 2; ++p) {
        EXPECT_EQ(rc.getPlayerHand(p)[0], Card::NOT_SET);
        EXPECT_EQ(rc.getPlayerHand(p)[1], Card::NOT_SET);
        for (int i = 0; i < 2; ++i) {
            EXPECT_EQ(
                rc.getStageIndepCanonicalCards(Stage::PREFLOP, p)[static_cast<size_t>(i)],
                Card::NOT_SET
            );
        }
        expectFlopCanonicalsUnset(rc, p);
        expectTurnCanonicalsUnset(rc, p);
        expectRiverCanonicalsUnset(rc, p);
    }
}

TEST(RoundCardsCanonicalTest, SinglePlayerFullRunoutCascade) {
    RoundCards rc(1);

    const uint8_t ah = Card::cardStringToIndex("Ah");
    const uint8_t qs = Card::cardStringToIndex("Qs");

    rc.setHand(0, Hand{ah, qs});

    const array<uint8_t, 3> flop{
        Card::cardStringToIndex("Jh"),
        Card::cardStringToIndex("Tc"),
        Card::cardStringToIndex("2s"),
    };
    rc.setFlop(flop);
    rc.setTurn(Card::cardStringToIndex("3h"));
    rc.setRiver(Card::cardStringToIndex("4d"));

    expectHandMatchesCanonicalPreflop(rc, 0);
    expectFlopCanonicals(rc, 0);
    expectTurnCanonicals(rc, 0);
    expectRiverCanonicals(rc, 0);
    EXPECT_TRUE(rc.isStageSet(Stage::RIVER));
}

TEST(RoundCardsCanonicalTest, DeadPlayerSkipsHandAndCanonicalIndexing) {
    RoundCards rc(3, vector<int>{1});

    EXPECT_EQ(rc.getNumberOfPlayers(), 3);
    EXPECT_TRUE(rc.alivePlayersIdx().isDead(1));
    EXPECT_FALSE(rc.alivePlayersIdx().isDead(0));
    EXPECT_FALSE(rc.alivePlayersIdx().isDead(2));

    EXPECT_THROW(rc.setHand(1, Hand{Card::cardStringToIndex("As"), Card::cardStringToIndex("Kd")}), invalid_argument);

    rc.setAliveHands(
        vector<Hand>{
            {Card::cardStringToIndex("2c"), Card::cardStringToIndex("3d")},
            {Card::cardStringToIndex("4h"), Card::cardStringToIndex("5s")},
        }
    );

    EXPECT_TRUE(rc.areHandsSet());
    expectHandMatchesCanonicalPreflop(rc, 0);
    expectHandMatchesCanonicalPreflop(rc, 2);
}

TEST(RoundCardsCanonicalTest, DuplicateHoleAndBoardCardThrows) {
    RoundCards rc(1);
    const uint8_t as = Card::cardStringToIndex("As");
    const uint8_t kd = Card::cardStringToIndex("Kd");
    rc.setHand(0, Hand{as, kd});

    const array<uint8_t, 3> flop_with_as{
        as,
        Card::cardStringToIndex("2c"),
        Card::cardStringToIndex("3d"),
    };
    EXPECT_THROW(rc.setFlop(flop_with_as), logic_error);
}

TEST(RoundCardsCanonicalTest, DuplicateAcrossPlayersThrows) {
    RoundCards rc(2);
    const uint8_t as = Card::cardStringToIndex("As");
    rc.setHand(0, Hand{as, Card::cardStringToIndex("Kd")});
    EXPECT_THROW(
        rc.setHand(1, Hand{as, Card::cardStringToIndex("2c")}),
        logic_error
    );
}
