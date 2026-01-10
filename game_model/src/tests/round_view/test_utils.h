#ifndef GAME_MODEL_TESTS_ROUND_VIEW_TEST_UTILS_H
#define GAME_MODEL_TESTS_ROUND_VIEW_TEST_UTILS_H

#include "game_model/hand_data/card.h"
#include "game_model/hand_data/hand.h"
#include "game_model/round_view/round_view.h"

#include <array>
#include <numeric>
#include <utility>
#include <vector>
#include <gtest/gtest.h>


using namespace std;

/**
 * Deals deterministic hands with the player at winner_idx receiving AA (the strongest hand).
 * Other players receive descending pairs: KK, QQ, JJ, TT, 99, 88, 77, 66.
 * Use with defaultBoard() to ensure winner_idx wins at showdown.
 */
inline void dealDeterministicHands(RoundView& view, int winner_idx) {
    vector<Hand> hands = {
        {Card::cardStringToIndex("As"), Card::cardStringToIndex("Ad")},
        {Card::cardStringToIndex("Ks"), Card::cardStringToIndex("Kd")},
        {Card::cardStringToIndex("Qs"), Card::cardStringToIndex("Qd")},
        {Card::cardStringToIndex("Js"), Card::cardStringToIndex("Jd")},
        {Card::cardStringToIndex("Ts"), Card::cardStringToIndex("Td")},
        {Card::cardStringToIndex("9s"), Card::cardStringToIndex("9d")},
        {Card::cardStringToIndex("8s"), Card::cardStringToIndex("8d")},
        {Card::cardStringToIndex("Ac"), Card::cardStringToIndex("3c")},
        {Card::cardStringToIndex("Ah"), Card::cardStringToIndex("2d")}
    };

    int n_players = view.getNumberOfPlayers();
    hands.resize(n_players);
    if (winner_idx > 0 && winner_idx < n_players) {
        swap(hands[0], hands[winner_idx]);
    }
    view.dealPlayerHands(hands);
}

/**
 * Deals deterministic hands in descending order: 
 * player 0 gets AA, player 1 gets KK, player 2 gets QQ, etc.
 * Equivalent to dealDeterministicHands(view, 0).
 */
inline void dealDeterministicHandsAAFirst(RoundView& view) {
    vector<Hand> hands = {
        {Card::cardStringToIndex("As"), Card::cardStringToIndex("Ad")},
        {Card::cardStringToIndex("Ks"), Card::cardStringToIndex("Kd")},
        {Card::cardStringToIndex("Qs"), Card::cardStringToIndex("Qd")},
        {Card::cardStringToIndex("Js"), Card::cardStringToIndex("Jd")},
        {Card::cardStringToIndex("Ts"), Card::cardStringToIndex("Td")},
        {Card::cardStringToIndex("9s"), Card::cardStringToIndex("9d")}
    };
    hands.resize(view.getNumberOfPlayers());
    view.dealPlayerHands(hands);
}

inline int sumStacks(const vector<int>& stacks) {
    return accumulate(stacks.begin(), stacks.end(), 0);
}

/**
 * Returns a static default board for testing: 2c 3d 4h 5s 7c.
 * This board contains no flush or straight possibilities, ensuring
 * hand rankings are determined purely by hole cards.
 */
inline const array<int, 5>& defaultBoard() {
    static const array<int, 5> kDefaultBoard = {
        Card::cardStringToIndex("2c"),
        Card::cardStringToIndex("3d"),
        Card::cardStringToIndex("4h"),
        Card::cardStringToIndex("6s"),
        Card::cardStringToIndex("7c")
    };
    return kDefaultBoard;
}


/**
 * Final board: 2c 3d 4h | 5s | 7c.
 * Advances the round to showdown by having all players check through
 * each betting street (preflop, flop, turn, river) using the default board.
 * Useful for tests that need to reach showdown without betting action.
 */
inline void advanceToShowdownWithDefaultBoard(RoundView& view) {
    const auto& board = defaultBoard();

    while (!view.roundFinished()) {
        int current_player_idx = view.getCurrentPlayerIdx();
        while (current_player_idx != -1) {
            BetResult bet = view.collectBet(0); // check
            EXPECT_EQ(bet.bet_type, CHECK) << "Player " << current_player_idx << " should check";
            current_player_idx = view.getCurrentPlayerIdx();
        }
        if (view.getCurrentStage() == PREFLOP) {
            view.advanceToFlop(board[0], board[1], board[2]);
        } else if (view.getCurrentStage() == FLOP) {
            view.advanceToTurn(board[3]);
        } else if (view.getCurrentStage() == TURN) {
            view.advanceToRiver(board[4]);
        } else if (view.getCurrentStage() == RIVER) {
            view.advanceToShowdown();
            ASSERT_TRUE(view.roundFinished()) << "Round should be finished after showdown";
        }
    }
}

#endif
