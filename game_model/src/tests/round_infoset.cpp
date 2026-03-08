#include "round_view/round_infoset.h"
#include "hand_data/card.h"
#include "hand_data/stage.h"
#include <gtest/gtest.h>

// ============================================================================
// Canonical Form Tests
// ============================================================================
class CanonicalFormTest : public ::testing::Test {
protected:
    // Helper to create a RoundInfoSet for testing
    RoundInfoSet createInfoSet(
        const Hand& hand,
        const vector<int>& community_cards,
        const vector<int>& starting_stacks = {100, 100},
        const vector<int>& current_stacks = {100, 100},
        const AllPlayersRoundActions& action_history = AllPlayersRoundActions(2)
    ) {
        return RoundInfoSet(hand, community_cards, starting_stacks, current_stacks, action_history);
    }
};

// Two hands that differ only by suit permutation should have the same canonical form
TEST_F(CanonicalFormTest, SuitPermutationProducesSameCanonicalForm) {
    // As Ks on flop Qs Js Ts (all spades)
    Hand hand1 = {Card::cardStringToIndex("As"), Card::cardStringToIndex("Ks")};
    vector<int> community1 = {
        Card::cardStringToIndex("Qs"),
        Card::cardStringToIndex("Js"),
        Card::cardStringToIndex("Ts")
    };
    RoundInfoSet info1 = createInfoSet(hand1, community1);

    // Ah Kh on flop Qh Jh Th (all hearts - suit permutation of above)
    Hand hand2 = {Card::cardStringToIndex("Ah"), Card::cardStringToIndex("Kh")};
    vector<int> community2 = {
        Card::cardStringToIndex("Qh"),
        Card::cardStringToIndex("Jh"),
        Card::cardStringToIndex("Th")
    };
    RoundInfoSet info2 = createInfoSet(hand2, community2);

    // Canonical forms should be identical
    EXPECT_EQ(info1.getCanonicalFormCards(), info2.getCanonicalFormCards());
}

// Different rank combinations should have different canonical forms
TEST_F(CanonicalFormTest, DifferentRanksProduceDifferentCanonicalForm) {
    Hand hand1 = {Card::cardStringToIndex("As"), Card::cardStringToIndex("Ks")};
    vector<int> community1 = {
        Card::cardStringToIndex("Qs"),
        Card::cardStringToIndex("Js"),
        Card::cardStringToIndex("Ts")
    };
    RoundInfoSet info1 = createInfoSet(hand1, community1);

    // Different ranks
    Hand hand2 = {Card::cardStringToIndex("As"), Card::cardStringToIndex("Qs")};
    vector<int> community2 = {
        Card::cardStringToIndex("Ks"),
        Card::cardStringToIndex("Js"),
        Card::cardStringToIndex("Ts")
    };
    RoundInfoSet info2 = createInfoSet(hand2, community2);

    EXPECT_NE(info1.getCanonicalFormCards(), info2.getCanonicalFormCards());
}

// All four suit rotations of pocket aces should have the same canonical form
TEST_F(CanonicalFormTest, PocketAcesAllSuitsCanonical) {
    vector<int> empty_community = {};
    
    // Test all 6 combinations of pocket aces
    vector<pair<string, string>> ace_pairs = {
        {"As", "Ah"}, {"As", "Ac"}, {"As", "Ad"},
        {"Ah", "Ac"}, {"Ah", "Ad"}, {"Ac", "Ad"}
    };

    vector<vector<uint8_t>> canonical_forms;
    for (const auto& [card1, card2] : ace_pairs) {
        Hand hand = {Card::cardStringToIndex(card1), Card::cardStringToIndex(card2)};
        RoundInfoSet info = createInfoSet(hand, empty_community);
        canonical_forms.push_back(info.getCanonicalFormCards());
    }

    // All canonical forms should be identical for pocket aces
    for (size_t i = 1; i < canonical_forms.size(); i++) {
        EXPECT_EQ(canonical_forms[0], canonical_forms[i]) 
            << "Pocket aces variant " << i << " should have same canonical form";
    }
}

// Suited hands with same ranks but different suits should have same canonical form
TEST_F(CanonicalFormTest, SuitedHandsSameCanonicalForm) {
    vector<int> empty_community = {};

    Hand hand1 = {Card::cardStringToIndex("As"), Card::cardStringToIndex("Ks")};
    RoundInfoSet info1 = createInfoSet(hand1, empty_community);

    Hand hand2 = {Card::cardStringToIndex("Ah"), Card::cardStringToIndex("Kh")};
    RoundInfoSet info2 = createInfoSet(hand2, empty_community);

    Hand hand3 = {Card::cardStringToIndex("Ac"), Card::cardStringToIndex("Kc")};
    RoundInfoSet info3 = createInfoSet(hand3, empty_community);

    Hand hand4 = {Card::cardStringToIndex("Ad"), Card::cardStringToIndex("Kd")};
    RoundInfoSet info4 = createInfoSet(hand4, empty_community);

    EXPECT_EQ(info1.getCanonicalFormCards(), info2.getCanonicalFormCards());
    EXPECT_EQ(info1.getCanonicalFormCards(), info3.getCanonicalFormCards());
    EXPECT_EQ(info1.getCanonicalFormCards(), info4.getCanonicalFormCards());
}

// Offsuit hands with same ranks should have same canonical form
TEST_F(CanonicalFormTest, OffsuitHandsSameCanonicalForm) {
    vector<int> empty_community = {};

    // AKo in different suit combinations
    Hand hand1 = {Card::cardStringToIndex("As"), Card::cardStringToIndex("Kh")};
    RoundInfoSet info1 = createInfoSet(hand1, empty_community);

    Hand hand2 = {Card::cardStringToIndex("Ah"), Card::cardStringToIndex("Kc")};
    RoundInfoSet info2 = createInfoSet(hand2, empty_community);

    EXPECT_EQ(info1.getCanonicalFormCards(), info2.getCanonicalFormCards());
}

// Suited and offsuit hands should have different canonical forms
TEST_F(CanonicalFormTest, SuitedVsOffsuitDifferentCanonicalForm) {
    vector<int> empty_community = {};

    Hand hand_suited = {Card::cardStringToIndex("As"), Card::cardStringToIndex("Ks")};
    RoundInfoSet info_suited = createInfoSet(hand_suited, empty_community);

    Hand hand_offsuit = {Card::cardStringToIndex("As"), Card::cardStringToIndex("Kh")};
    RoundInfoSet info_offsuit = createInfoSet(hand_offsuit, empty_community);

    EXPECT_NE(info_suited.getCanonicalFormCards(), info_offsuit.getCanonicalFormCards());
}

// Community cards should be included in canonical form
TEST_F(CanonicalFormTest, CommunityCardsIncludedInCanonicalForm) {
    Hand hand = {Card::cardStringToIndex("As"), Card::cardStringToIndex("Ks")};
    
    vector<int> flop1 = {
        Card::cardStringToIndex("Qs"),
        Card::cardStringToIndex("Js"),
        Card::cardStringToIndex("Ts")
    };
    RoundInfoSet info1 = createInfoSet(hand, flop1);

    vector<int> flop2 = {
        Card::cardStringToIndex("Qh"),
        Card::cardStringToIndex("Jh"),
        Card::cardStringToIndex("Th")
    };
    RoundInfoSet info2 = createInfoSet(hand, flop2);

    // Different community cards should produce different canonical forms
    // (even though ranks are same, suit relations with hole cards differ)
    EXPECT_NE(info1.getCanonicalFormCards(), info2.getCanonicalFormCards());
}

// Hand ordering should be consistent (cards sorted in hand)
TEST_F(CanonicalFormTest, HandOrderingNormalized) {
    vector<int> empty_community = {};

    // Same cards in different order
    Hand hand1 = {Card::cardStringToIndex("As"), Card::cardStringToIndex("Ks")};
    Hand hand2 = {Card::cardStringToIndex("Ks"), Card::cardStringToIndex("As")};

    RoundInfoSet info1 = createInfoSet(hand1, empty_community);
    RoundInfoSet info2 = createInfoSet(hand2, empty_community);

    EXPECT_EQ(info1.getCanonicalFormCards(), info2.getCanonicalFormCards());
}

// Flop cards should be sorted for canonical form
TEST_F(CanonicalFormTest, FlopCardsSorted) {
    Hand hand = {Card::cardStringToIndex("As"), Card::cardStringToIndex("Ks")};

    // Same flop cards in different orders
    vector<int> flop1 = {
        Card::cardStringToIndex("Qs"),
        Card::cardStringToIndex("Js"),
        Card::cardStringToIndex("Ts")
    };
    vector<int> flop2 = {
        Card::cardStringToIndex("Ts"),
        Card::cardStringToIndex("Qs"),
        Card::cardStringToIndex("Js")
    };

    RoundInfoSet info1 = createInfoSet(hand, flop1);
    RoundInfoSet info2 = createInfoSet(hand, flop2);

    EXPECT_EQ(info1.getCanonicalFormCards(), info2.getCanonicalFormCards());
}

// Full board canonical form test
TEST_F(CanonicalFormTest, FullBoardCanonicalForm) {
    // River board with all 5 community cards
    Hand hand = {Card::cardStringToIndex("As"), Card::cardStringToIndex("Ks")};
    vector<int> board1 = {
        Card::cardStringToIndex("Qs"),
        Card::cardStringToIndex("Js"),
        Card::cardStringToIndex("Ts"),
        Card::cardStringToIndex("9s"),
        Card::cardStringToIndex("8s")
    };
    RoundInfoSet info1 = createInfoSet(hand, board1);

    // Same situation with hearts instead of spades
    Hand hand2 = {Card::cardStringToIndex("Ah"), Card::cardStringToIndex("Kh")};
    vector<int> board2 = {
        Card::cardStringToIndex("Qh"),
        Card::cardStringToIndex("Jh"),
        Card::cardStringToIndex("Th"),
        Card::cardStringToIndex("9h"),
        Card::cardStringToIndex("8h")
    };
    RoundInfoSet info2 = createInfoSet(hand2, board2);

    EXPECT_EQ(info1.getCanonicalFormCards(), info2.getCanonicalFormCards());

    // Canonical form should have 7 cards (2 hole + 5 community)
    EXPECT_EQ(info1.getCanonicalFormCards().size(), 7u);
}

// Test hash consistency with canonical forms
TEST_F(CanonicalFormTest, HashConsistentWithCanonicalForm) {
    RoundInfoSetRepr hasher;

    Hand hand1 = {Card::cardStringToIndex("As"), Card::cardStringToIndex("Ks")};
    vector<int> community1 = {
        Card::cardStringToIndex("Qs"),
        Card::cardStringToIndex("Js"),
        Card::cardStringToIndex("Ts")
    };
    RoundInfoSet info1 = createInfoSet(hand1, community1);

    // Suit permutation should hash to same value
    Hand hand2 = {Card::cardStringToIndex("Ah"), Card::cardStringToIndex("Kh")};
    vector<int> community2 = {
        Card::cardStringToIndex("Qh"),
        Card::cardStringToIndex("Jh"),
        Card::cardStringToIndex("Th")
    };
    RoundInfoSet info2 = createInfoSet(hand2, community2);

    EXPECT_EQ(hasher(info1), hasher(info2));
}


// ============================================================================
// Byte Conversion Tests
// ============================================================================
class ByteConversionTest : public ::testing::Test {
protected:
    RoundInfoSet createInfoSet(
        const Hand& hand,
        const vector<int>& community_cards,
        const vector<int>& starting_stacks,
        const vector<int>& current_stacks,
        const AllPlayersRoundActions& action_history
    ) {
        return RoundInfoSet(hand, community_cards, starting_stacks, current_stacks, action_history);
    }
};

// Basic round-trip conversion test
TEST_F(ByteConversionTest, BasicRoundTrip) {
    Hand hand = {Card::cardStringToIndex("As"), Card::cardStringToIndex("Ks")};
    vector<int> community = {
        Card::cardStringToIndex("Qs"),
        Card::cardStringToIndex("Js"),
        Card::cardStringToIndex("Ts"),
        Card::cardStringToIndex("9s"),
        Card::cardStringToIndex("8s")
    };
    vector<int> starting_stacks = {100, 100};
    vector<int> current_stacks = {100, 100};
    AllPlayersRoundActions action_history(2);

    RoundInfoSet original = createInfoSet(hand, community, starting_stacks, current_stacks, action_history);
    vector<byte> bytes = original.toBytes();
    RoundInfoSet restored = RoundInfoSet::fromBytes(bytes);

    EXPECT_EQ(original.getCanonicalFormCards(), restored.getCanonicalFormCards());
    EXPECT_EQ(original.getStartingStacks(), restored.getStartingStacks());
}

// Test int to bytes and bytes to int conversion
TEST_F(ByteConversionTest, IntBytesConversion) {
    // Test various int values
    vector<int> test_values = {0, 1, 255, 256, 1000, 10000, 100000, INT_MAX};
    
    for (int val : test_values) {
        array<byte, 4> bytes = IRoundInfoSet::intToBytes(val);
        int restored = IRoundInfoSet::bytesToInt(bytes);
        EXPECT_EQ(val, restored) << "Failed for value: " << val;
    }
}

// Test negative int conversion
TEST_F(ByteConversionTest, NegativeIntConversion) {
    vector<int> test_values = {-1, -100, -10000, INT_MIN};
    
    for (int val : test_values) {
        array<byte, 4> bytes = IRoundInfoSet::intToBytes(val);
        int restored = IRoundInfoSet::bytesToInt(bytes);
        EXPECT_EQ(val, restored) << "Failed for negative value: " << val;
    }
}

// Test with action history
TEST_F(ByteConversionTest, WithActionHistory) {
    // sorted in ascending order
    Hand hand = {Card::cardStringToIndex("Ks"), Card::cardStringToIndex("As")};
    vector<int> community = {
        Card::cardStringToIndex("Qs"),
        Card::cardStringToIndex("Js"),
        Card::cardStringToIndex("Ts"),
        Card::cardStringToIndex("9s"),
        Card::cardStringToIndex("8s")
    };
    vector<int> starting_stacks = {1000, 1000};
    vector<int> current_stacks = {950, 950};

    AllPlayersRoundActions action_history(2);
    // Player 0 preflop actions: post SB (1), call (24)
    action_history[0][PREFLOP] = {1, 24};
    // Player 1 preflop actions: post BB (2), raise to 25
    action_history[1][PREFLOP] = {2, 23};
    // Flop actions
    action_history[0][FLOP] = {0, 25};  // check, call
    action_history[1][FLOP] = {25};     // bet

    RoundInfoSet original = createInfoSet(
        hand, community, starting_stacks, current_stacks, action_history
    );
    vector<byte> bytes = original.toBytes();
    
    // Verify bytes contain expected data
    EXPECT_GT(bytes.size(), 0u);
    
    // First 7 bytes should be cards (2 hole + 5 community)
    EXPECT_EQ(int(bytes[0]), hand[0]);
    EXPECT_EQ(int(bytes[1]), hand[1]);
}

// Test with different player counts
TEST_F(ByteConversionTest, ThreePlayerGame) {
    Hand hand = {Card::cardStringToIndex("As"), Card::cardStringToIndex("Ks")};
    vector<int> community = {
        Card::cardStringToIndex("Qs"),
        Card::cardStringToIndex("Js"),
        Card::cardStringToIndex("Ts"),
        Card::cardStringToIndex("9s"),
        Card::cardStringToIndex("8s")
    };
    vector<int> starting_stacks = {100, 100, 100};
    vector<int> current_stacks = {90, 90, 90};
    AllPlayersRoundActions action_history(3);

    RoundInfoSet original = createInfoSet(hand, community, starting_stacks, current_stacks, action_history);
    vector<byte> bytes = original.toBytes();
    RoundInfoSet restored = RoundInfoSet::fromBytes(bytes);

    EXPECT_EQ(original.getStartingStacks(), restored.getStartingStacks());
    EXPECT_EQ(original.getStartingStacks().size(), 3u);
}

// Test with large stack values
TEST_F(ByteConversionTest, LargeStackValues) {
    Hand hand = {Card::cardStringToIndex("As"), Card::cardStringToIndex("Ks")};
    vector<int> community = {
        Card::cardStringToIndex("Qs"),
        Card::cardStringToIndex("Js"),
        Card::cardStringToIndex("Ts"),
        Card::cardStringToIndex("9s"),
        Card::cardStringToIndex("8s")
    };
    vector<int> starting_stacks = {1000000, 1000000};
    vector<int> current_stacks = {999000, 999000};
    AllPlayersRoundActions action_history(2);

    RoundInfoSet original = createInfoSet(hand, community, starting_stacks, current_stacks, action_history);
    vector<byte> bytes = original.toBytes();
    RoundInfoSet restored = RoundInfoSet::fromBytes(bytes);

    EXPECT_EQ(original.getStartingStacks(), restored.getStartingStacks());
}

// Test toBytes produces consistent output
TEST_F(ByteConversionTest, ConsistentSerialization) {
    Hand hand = {Card::cardStringToIndex("As"), Card::cardStringToIndex("Ks")};
    vector<int> community = {
        Card::cardStringToIndex("Qs"),
        Card::cardStringToIndex("Js"),
        Card::cardStringToIndex("Ts"),
        Card::cardStringToIndex("9s"),
        Card::cardStringToIndex("8s")
    };
    vector<int> starting_stacks = {100, 100};
    vector<int> current_stacks = {100, 100};
    AllPlayersRoundActions action_history(2);

    RoundInfoSet info1 = createInfoSet(hand, community, starting_stacks, current_stacks, action_history);
    RoundInfoSet info2 = createInfoSet(hand, community, starting_stacks, current_stacks, action_history);

    EXPECT_EQ(info1.toBytes(), info2.toBytes());
}

// Test JSON serialization consistency
TEST_F(ByteConversionTest, JsonSerialization) {
    Hand hand = {Card::cardStringToIndex("As"), Card::cardStringToIndex("Ks")};
    vector<int> community = {
        Card::cardStringToIndex("Qs"),
        Card::cardStringToIndex("Js"),
        Card::cardStringToIndex("Ts"),
        Card::cardStringToIndex("9s"),
        Card::cardStringToIndex("8s")
    };
    vector<int> starting_stacks = {100, 100};
    vector<int> current_stacks = {95, 95};
    AllPlayersRoundActions action_history(2);
    action_history[0][PREFLOP] = {1, 4};
    action_history[1][PREFLOP] = {2, 3};

    RoundInfoSet info = createInfoSet(hand, community, starting_stacks, current_stacks, action_history);
    
    string json_str = info.toJsonString();
    EXPECT_FALSE(json_str.empty());
    
    // Verify JSON contains expected keys
    json j = info.toJson();
    EXPECT_TRUE(j.contains("cards"));
    EXPECT_TRUE(j.contains("starting_stacks"));
    EXPECT_TRUE(j.contains("current_stacks"));
    EXPECT_TRUE(j.contains("action_history"));
}

// Test empty community cards (preflop)
TEST_F(ByteConversionTest, PreflopNoCommunityCards) {
    Hand hand = {Card::cardStringToIndex("As"), Card::cardStringToIndex("Ks")};
    // Preflop with no community cards - but toBytes assumes 5 community cards
    // This tests the current implementation behavior
    vector<int> community = {0, 0, 0, 0, 0};  // Placeholder for preflop
    vector<int> starting_stacks = {100, 100};
    vector<int> current_stacks = {99, 98};
    AllPlayersRoundActions action_history(2);
    action_history[0][PREFLOP] = {1};
    action_history[1][PREFLOP] = {2};

    RoundInfoSet original = createInfoSet(hand, community, starting_stacks, current_stacks, action_history);
    vector<byte> bytes = original.toBytes();
    
    // Should be able to serialize without crash
    EXPECT_GT(bytes.size(), 0u);
}

// Test card values fit in single byte
TEST_F(ByteConversionTest, CardValuesFitInByte) {
    // Cards are 0-51, should fit in single byte
    for (int card = 0; card < 52; card++) {
        EXPECT_LE(card, 255);
        EXPECT_GE(card, 0);
        byte b = byte(card);
        EXPECT_EQ(int(b), card);
    }
}

// Complex multi-player action history full round-trip test
// Simulates a 6-player hand that goes to river with various actions on each street
TEST_F(ByteConversionTest, ComplexMultiPlayerActionHistoryRoundTrip) {
    // Hero holds Ac Kd
    Hand hand = {Card::cardStringToIndex("Ac"), Card::cardStringToIndex("Kd")};
    
    // Full river board: Ah 7s 2c | Qd | 9h
    vector<int> community = {
        Card::cardStringToIndex("Ah"),  // flop 1
        Card::cardStringToIndex("7s"),  // flop 2
        Card::cardStringToIndex("2c"),  // flop 3
        Card::cardStringToIndex("Qd"),  // turn
        Card::cardStringToIndex("9h")   // river
    };
    
    // 6 players with varying stack sizes
    vector<int> starting_stacks = {10000, 8500, 12000, 5000, 15000, 7500};
    
    // 6-player action history
    AllPlayersRoundActions action_history(6);
    
    // PREFLOP: UTG opens, MP calls, CO 3-bets, BTN cold-calls, SB folds, BB calls, UTG folds, MP calls, CO 4-bets, BTN folds, BB 5-bet shoves
    // Player 0 (SB): posts 50, folds to 3-bet
    action_history[0][PREFLOP] = {50, -1};  // -1 = fold
    // Player 1 (BB): posts 100, calls 3-bet to 750, calls 4-bet to 2200, 5-bet all-in to 8500
    action_history[1][PREFLOP] = {100, 650, 1450, 6300};
    // Player 2 (UTG): opens to 250, folds to 3-bet
    action_history[2][PREFLOP] = {250, -1};
    // Player 3 (MP): calls 250, calls 3-bet to 750
    action_history[3][PREFLOP] = {250, 500, -1};  // folds to 4-bet
    // Player 4 (CO): 3-bets to 750, 4-bets to 2200, calls 5-bet all-in (calls 6300 more)
    action_history[4][PREFLOP] = {750, 1450, 6300};
    // Player 5 (BTN): cold-calls 750, folds to 4-bet
    action_history[5][PREFLOP] = {750, -1};
    
    // FLOP: Ah 7s 2c - only BB (player 1) and CO (player 4) remain, both all-in so no action
    // (empty arrays for folded players and all-in players)
    action_history[0][FLOP] = {};
    action_history[1][FLOP] = {};
    action_history[2][FLOP] = {};
    action_history[3][FLOP] = {};
    action_history[4][FLOP] = {};
    action_history[5][FLOP] = {};
    
    // TURN: Qd - still all-in, no action
    action_history[0][TURN] = {};
    action_history[1][TURN] = {};
    action_history[2][TURN] = {};
    action_history[3][TURN] = {};
    action_history[4][TURN] = {};
    action_history[5][TURN] = {};
    
    // RIVER: 9h - still all-in, no action
    action_history[0][RIVER] = {};
    action_history[1][RIVER] = {};
    action_history[2][RIVER] = {};
    action_history[3][RIVER] = {};
    action_history[4][RIVER] = {};
    action_history[5][RIVER] = {};
    
    // Current stacks after all action (folded players retain remaining, all-in players at 0)
    // SB: 10000 - 50 = 9950
    // BB: 8500 - 8500 = 0 (all-in)
    // UTG: 12000 - 250 = 11750
    // MP: 5000 - 750 = 4250
    // CO: 15000 - 8500 = 6500 (called the 5-bet)
    // BTN: 7500 - 750 = 6750
    vector<int> current_stacks = {9950, 0, 11750, 4250, 6500, 6750};
    
    RoundInfoSet original = createInfoSet(hand, community, starting_stacks, current_stacks, action_history);
    
    // Serialize to bytes
    vector<byte> bytes = original.toBytes();
    EXPECT_GT(bytes.size(), 0u) << "Serialized bytes should not be empty";
    
    // Deserialize back
    RoundInfoSet restored = RoundInfoSet::fromBytes(bytes);
    
    // Compare all fields
    // 1. Cards (canonical form)
    EXPECT_EQ(original.getCanonicalFormCards(), restored.getCanonicalFormCards())
        << "Canonical form cards should match after round-trip";
    
    // 2. Starting stacks
    EXPECT_EQ(original.getStartingStacks(), restored.getStartingStacks())
        << "Starting stacks should match after round-trip";
    EXPECT_EQ(restored.getStartingStacks().size(), 6u);
    for (size_t i = 0; i < 6; i++) {
        EXPECT_EQ(original.getStartingStacks()[i], restored.getStartingStacks()[i])
            << "Starting stack mismatch for player " << i;
    }
    
    // 3. Action history
    const AllPlayersRoundActions& orig_history = original.getActionHistory();
    const AllPlayersRoundActions& rest_history = restored.getActionHistory();
    EXPECT_EQ(orig_history.size(), rest_history.size())
        << "Action history player count should match";
    
    for (size_t player = 0; player < orig_history.size(); player++) {
        for (int street = PREFLOP; street <= RIVER; street++) {
            EXPECT_EQ(orig_history[player][street], rest_history[player][street])
                << "Action history mismatch for player " << player << " on street " << street;
        }
    }
    
    // 4. JSON round-trip should also work
    string json_str = original.toJsonString();
    EXPECT_FALSE(json_str.empty());
    json j = original.toJson();
    EXPECT_EQ(j["starting_stacks"].size(), 6u);
    EXPECT_EQ(j["action_history"].size(), 6u);
    
    // 5. Hash should be consistent
    RoundInfoSetRepr hasher;
    EXPECT_EQ(hasher(original), hasher(restored))
        << "Hash should be identical for original and restored infosets";
}

// Complex 4-player hand with action on all streets
TEST_F(ByteConversionTest, FourPlayerFullStreetActionRoundTrip) {
    Hand hand = {Card::cardStringToIndex("Jh"), Card::cardStringToIndex("Th")};
    
    // Board: Kh 9h 2d | 8s | 7c (hero has flush draw that misses)
    vector<int> community = {
        Card::cardStringToIndex("Kh"),
        Card::cardStringToIndex("9h"),
        Card::cardStringToIndex("2d"),
        Card::cardStringToIndex("8s"),
        Card::cardStringToIndex("7c")
    };
    
    vector<int> starting_stacks = {500, 500, 500, 500};
    
    AllPlayersRoundActions action_history(4);
    
    // PREFLOP: Standard open and calls
    // Player 0 (SB): posts 2, completes to 10
    action_history[0][PREFLOP] = {2, 8};
    // Player 1 (BB): posts 5, raises to 20
    action_history[1][PREFLOP] = {5, 15};
    // Player 2 (BTN): calls 20
    action_history[2][PREFLOP] = {20};
    // Player 3 (CO): folds
    action_history[3][PREFLOP] = {-1};
    
    // FLOP: Kh 9h 2d - 3 players remain
    // Player 0: checks, calls 30
    action_history[0][FLOP] = {0, 30};
    // Player 1: bets 30, calls raise to 90
    action_history[1][FLOP] = {30, 60};
    // Player 2: raises to 90
    action_history[2][FLOP] = {90};
    // Player 3: already folded
    action_history[3][FLOP] = {};
    
    // TURN: 8s - still 3 players
    // Player 0: checks, folds
    action_history[0][TURN] = {0, -1};
    // Player 1: checks
    action_history[1][TURN] = {0};
    // Player 2: bets 100
    action_history[2][TURN] = {100};
    // Player 3: already folded
    action_history[3][TURN] = {};
    
    // RIVER: 7c - 2 players remain (player 1 and 2)
    // Player 1: checks, calls 150
    action_history[1][RIVER] = {0, 150};
    // Player 2: bets 150
    action_history[2][RIVER] = {150};
    // Player 0 and 3: already folded
    action_history[0][RIVER] = {};
    action_history[3][RIVER] = {};
    
    // Current stacks after all action
    // Player 0: 500 - 10 - 30 = 460 (folded on turn)
    // Player 1: 500 - 20 - 90 - 0 - 150 = 240
    // Player 2: 500 - 20 - 90 - 100 - 150 = 140
    // Player 3: 500 (folded preflop)
    vector<int> current_stacks = {460, 240, 140, 500};
    
    RoundInfoSet original = createInfoSet(hand, community, starting_stacks, current_stacks, action_history);
    
    vector<byte> bytes = original.toBytes();
    RoundInfoSet restored = RoundInfoSet::fromBytes(bytes);
    
    // Verify canonical form cards
    EXPECT_EQ(original.getCanonicalFormCards(), restored.getCanonicalFormCards());
    
    // Verify starting stacks
    EXPECT_EQ(original.getStartingStacks(), restored.getStartingStacks());
    
    // Verify action history in detail
    const AllPlayersRoundActions& orig_history = original.getActionHistory();
    const AllPlayersRoundActions& rest_history = restored.getActionHistory();
    
    ASSERT_EQ(orig_history.size(), rest_history.size());
    
    // Check each player's actions on each street
    for (size_t player = 0; player < 4; player++) {
        for (int street = PREFLOP; street <= RIVER; street++) {
            const auto& orig_actions = orig_history[player][street];
            const auto& rest_actions = rest_history[player][street];
            
            ASSERT_EQ(orig_actions.size(), rest_actions.size())
                << "Action count mismatch for player " << player << " street " << street;
            
            for (size_t action_idx = 0; action_idx < orig_actions.size(); action_idx++) {
                EXPECT_EQ(orig_actions[action_idx], rest_actions[action_idx])
                    << "Action mismatch for player " << player 
                    << " street " << street 
                    << " action " << action_idx;
            }
        }
    }
    
    // Hash consistency
    RoundInfoSetRepr hasher;
    EXPECT_EQ(hasher(original), hasher(restored));
}

