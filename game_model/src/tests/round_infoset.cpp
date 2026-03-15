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
        const vector<uint8_t>& community_cards,
        const vector<int>& starting_stacks = {100, 100},
        const vector<int>& current_stacks = {100, 100},
        const RoundActions& action_history = initialRoundActions()
    ) {
        return RoundInfoSet(hand, community_cards, starting_stacks, current_stacks, action_history);
    }
};

// Two hands that differ only by suit permutation should have the same canonical form
TEST_F(CanonicalFormTest, SuitPermutationProducesSameCanonicalForm) {
    // As Ks on flop Qs Js Ts (all spades)
    Hand hand1 = {Card::cardStringToIndex("As"), Card::cardStringToIndex("Ks")};
    vector<uint8_t> community1 = {
        Card::cardStringToIndex("Qs"),
        Card::cardStringToIndex("Js"),
        Card::cardStringToIndex("Ts")
    };
    RoundInfoSet info1 = createInfoSet(hand1, community1);

    // Ah Kh on flop Qh Jh Th (all hearts - suit permutation of above)
    Hand hand2 = {Card::cardStringToIndex("Ah"), Card::cardStringToIndex("Kh")};
    vector<uint8_t> community2 = {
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
    vector<uint8_t> community1 = {
        Card::cardStringToIndex("Qs"),
        Card::cardStringToIndex("Js"),
        Card::cardStringToIndex("Ts")
    };
    RoundInfoSet info1 = createInfoSet(hand1, community1);

    // Different ranks
    Hand hand2 = {Card::cardStringToIndex("As"), Card::cardStringToIndex("Qs")};
    vector<uint8_t> community2 = {
        Card::cardStringToIndex("Ks"),
        Card::cardStringToIndex("Js"),
        Card::cardStringToIndex("Ts")
    };
    RoundInfoSet info2 = createInfoSet(hand2, community2);

    EXPECT_NE(info1.getCanonicalFormCards(), info2.getCanonicalFormCards());
}

// All four suit rotations of pocket aces should have the same canonical form
TEST_F(CanonicalFormTest, PocketAcesAllSuitsCanonical) {
    vector<uint8_t> empty_community = {};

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
    vector<uint8_t> empty_community = {};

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
    vector<uint8_t> empty_community = {};

    // AKo in different suit combinations
    Hand hand1 = {Card::cardStringToIndex("As"), Card::cardStringToIndex("Kh")};
    RoundInfoSet info1 = createInfoSet(hand1, empty_community);

    Hand hand2 = {Card::cardStringToIndex("Ah"), Card::cardStringToIndex("Kc")};
    RoundInfoSet info2 = createInfoSet(hand2, empty_community);

    EXPECT_EQ(info1.getCanonicalFormCards(), info2.getCanonicalFormCards());
}

// Suited and offsuit hands should have different canonical forms
TEST_F(CanonicalFormTest, SuitedVsOffsuitDifferentCanonicalForm) {
    vector<uint8_t> empty_community = {};

    Hand hand_suited = {Card::cardStringToIndex("As"), Card::cardStringToIndex("Ks")};
    RoundInfoSet info_suited = createInfoSet(hand_suited, empty_community);

    Hand hand_offsuit = {Card::cardStringToIndex("As"), Card::cardStringToIndex("Kh")};
    RoundInfoSet info_offsuit = createInfoSet(hand_offsuit, empty_community);

    EXPECT_NE(info_suited.getCanonicalFormCards(), info_offsuit.getCanonicalFormCards());
}

// Community cards should be included in canonical form
TEST_F(CanonicalFormTest, CommunityCardsIncludedInCanonicalForm) {
    Hand hand = {Card::cardStringToIndex("As"), Card::cardStringToIndex("Ks")};

    vector<uint8_t> flop1 = {
        Card::cardStringToIndex("Qs"),
        Card::cardStringToIndex("Js"),
        Card::cardStringToIndex("Ts")
    };
    RoundInfoSet info1 = createInfoSet(hand, flop1);

    vector<uint8_t> flop2 = {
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
    vector<uint8_t> empty_community = {};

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
    vector<uint8_t> flop1 = {
        Card::cardStringToIndex("Qs"),
        Card::cardStringToIndex("Js"),
        Card::cardStringToIndex("Ts")
    };
    vector<uint8_t> flop2 = {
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
    vector<uint8_t> board1 = {
        Card::cardStringToIndex("Qs"),
        Card::cardStringToIndex("Js"),
        Card::cardStringToIndex("Ts"),
        Card::cardStringToIndex("9s"),
        Card::cardStringToIndex("8s")
    };
    RoundInfoSet info1 = createInfoSet(hand, board1);

    // Same situation with hearts instead of spades
    Hand hand2 = {Card::cardStringToIndex("Ah"), Card::cardStringToIndex("Kh")};
    vector<uint8_t> board2 = {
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
    InfoSetIdRep hasher;

    Hand hand1 = {Card::cardStringToIndex("As"), Card::cardStringToIndex("Ks")};
    vector<uint8_t> community1 = {
        Card::cardStringToIndex("Qs"),
        Card::cardStringToIndex("Js"),
        Card::cardStringToIndex("Ts")
    };
    RoundInfoSet info1 = createInfoSet(hand1, community1);

    // Suit permutation should hash to same value
    Hand hand2 = {Card::cardStringToIndex("Ah"), Card::cardStringToIndex("Kh")};
    vector<uint8_t> community2 = {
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
        const vector<uint8_t>& community_cards,
        const vector<int>& starting_stacks,
        const vector<int>& current_stacks,
        const RoundActions& action_history
    ) {
        return RoundInfoSet(hand, community_cards, starting_stacks, current_stacks, action_history);
    }
};

// Basic round-trip conversion test
TEST_F(ByteConversionTest, BasicRoundTrip) {
    Hand hand = {Card::cardStringToIndex("As"), Card::cardStringToIndex("Ks")};
    vector<uint8_t> community = {
        Card::cardStringToIndex("Qs"),
        Card::cardStringToIndex("Js"),
        Card::cardStringToIndex("Ts"),
        Card::cardStringToIndex("9s"),
        Card::cardStringToIndex("8s")
    };
    vector<int> starting_stacks = {100, 100};
    vector<int> current_stacks = {100, 100};
    RoundActions action_history = initialRoundActions();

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
    vector<uint8_t> community = {
        Card::cardStringToIndex("Qs"),
        Card::cardStringToIndex("Js"),
        Card::cardStringToIndex("Ts"),
        Card::cardStringToIndex("9s"),
        Card::cardStringToIndex("8s")
    };
    vector<int> starting_stacks = {1000, 1000};
    vector<int> current_stacks = {950, 950};

    RoundActions action_history = initialRoundActions();
    action_history[PREFLOP] = {1, 2, 24, 23};
    action_history[FLOP] = {0, 25, 25};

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
    vector<uint8_t> community = {
        Card::cardStringToIndex("Qs"),
        Card::cardStringToIndex("Js"),
        Card::cardStringToIndex("Ts"),
        Card::cardStringToIndex("9s"),
        Card::cardStringToIndex("8s")
    };
    vector<int> starting_stacks = {100, 100, 100};
    vector<int> current_stacks = {90, 90, 90};
    RoundActions action_history = initialRoundActions();

    RoundInfoSet original = createInfoSet(hand, community, starting_stacks, current_stacks, action_history);
    vector<byte> bytes = original.toBytes();
    RoundInfoSet restored = RoundInfoSet::fromBytes(bytes);

    EXPECT_EQ(original.getStartingStacks(), restored.getStartingStacks());
    EXPECT_EQ(original.getStartingStacks().size(), 3u);
}

// Test with large stack values
TEST_F(ByteConversionTest, LargeStackValues) {
    Hand hand = {Card::cardStringToIndex("As"), Card::cardStringToIndex("Ks")};
    vector<uint8_t> community = {
        Card::cardStringToIndex("Qs"),
        Card::cardStringToIndex("Js"),
        Card::cardStringToIndex("Ts"),
        Card::cardStringToIndex("9s"),
        Card::cardStringToIndex("8s")
    };
    vector<int> starting_stacks = {1000000, 1000000};
    vector<int> current_stacks = {999000, 999000};
    RoundActions action_history = initialRoundActions();

    RoundInfoSet original = createInfoSet(hand, community, starting_stacks, current_stacks, action_history);
    vector<byte> bytes = original.toBytes();
    RoundInfoSet restored = RoundInfoSet::fromBytes(bytes);

    EXPECT_EQ(original.getStartingStacks(), restored.getStartingStacks());
}

// Test toBytes produces consistent output
TEST_F(ByteConversionTest, ConsistentSerialization) {
    Hand hand = {Card::cardStringToIndex("As"), Card::cardStringToIndex("Ks")};
    vector<uint8_t> community = {
        Card::cardStringToIndex("Qs"),
        Card::cardStringToIndex("Js"),
        Card::cardStringToIndex("Ts"),
        Card::cardStringToIndex("9s"),
        Card::cardStringToIndex("8s")
    };
    vector<int> starting_stacks = {100, 100};
    vector<int> current_stacks = {100, 100};
    RoundActions action_history = initialRoundActions();

    RoundInfoSet info1 = createInfoSet(hand, community, starting_stacks, current_stacks, action_history);
    RoundInfoSet info2 = createInfoSet(hand, community, starting_stacks, current_stacks, action_history);

    EXPECT_EQ(info1.toBytes(), info2.toBytes());
}

// Test JSON serialization consistency
TEST_F(ByteConversionTest, JsonSerialization) {
    Hand hand = {Card::cardStringToIndex("As"), Card::cardStringToIndex("Ks")};
    vector<uint8_t> community = {
        Card::cardStringToIndex("Qs"),
        Card::cardStringToIndex("Js"),
        Card::cardStringToIndex("Ts"),
        Card::cardStringToIndex("9s"),
        Card::cardStringToIndex("8s")
    };
    vector<int> starting_stacks = {100, 100};
    vector<int> current_stacks = {95, 95};
    RoundActions action_history = initialRoundActions();
    action_history[PREFLOP] = {1, 2, 4, 3};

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
    vector<uint8_t> community = {0, 0, 0, 0, 0};  // Placeholder for preflop
    vector<int> starting_stacks = {100, 100};
    vector<int> current_stacks = {99, 98};
    RoundActions action_history = initialRoundActions();
    action_history[PREFLOP] = {1, 2};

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
    vector<uint8_t> community = {
        Card::cardStringToIndex("Ah"),  // flop 1
        Card::cardStringToIndex("7s"),  // flop 2
        Card::cardStringToIndex("2c"),  // flop 3
        Card::cardStringToIndex("Qd"),  // turn
        Card::cardStringToIndex("9h")   // river
    };
    
    // 6 players with varying stack sizes
    vector<int> starting_stacks = {10000, 8500, 12000, 5000, 15000, 7500};
    
    RoundActions action_history = initialRoundActions();
    // PREFLOP: SB posts 50, BB posts 100, UTG opens 250, MP calls 250,
    // CO 3-bets 750, BTN cold-calls 750, SB folds, BB calls 650,
    // UTG folds, MP calls 500, CO 4-bets 1450, BTN folds,
    // BB calls 1450, CO calls 6300, BB 5-bet all-in 6300
    action_history[PREFLOP] = {50, 100, 250, 250, 750, 750, -1, 650, -1, 500, 1450, -1, 1450, 6300, 6300};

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
    const RoundActions& orig_history = original.getActionHistory();
    const RoundActions& rest_history = restored.getActionHistory();
    for (int street = PREFLOP; street <= RIVER; street++) {
        EXPECT_EQ(orig_history[street], rest_history[street])
            << "Action history mismatch on street " << street;
    }
    
    // 4. JSON round-trip should also work
    string json_str = original.toJsonString();
    EXPECT_FALSE(json_str.empty());
    json j = original.toJson();
    EXPECT_EQ(j["starting_stacks"].size(), 6u);
    EXPECT_EQ(j["action_history"].size(), 4u);
    
    // 5. Hash should be consistent
    InfoSetIdRep hasher;
    EXPECT_EQ(hasher(original), hasher(restored))
        << "Hash should be identical for original and restored infosets";
}

// Complex 4-player hand with action on all streets
TEST_F(ByteConversionTest, FourPlayerFullStreetActionRoundTrip) {
    Hand hand = {Card::cardStringToIndex("Jh"), Card::cardStringToIndex("Th")};
    
    // Board: Kh 9h 2d | 8s | 7c (hero has flush draw that misses)
    vector<uint8_t> community = {
        Card::cardStringToIndex("Kh"),
        Card::cardStringToIndex("9h"),
        Card::cardStringToIndex("2d"),
        Card::cardStringToIndex("8s"),
        Card::cardStringToIndex("7c")
    };
    
    vector<int> starting_stacks = {500, 500, 500, 500};
    
    RoundActions action_history = initialRoundActions();
    // PREFLOP: SB posts 2, BB posts 5, BTN calls 20, CO folds, SB completes to 10, BB raises to 20
    action_history[PREFLOP] = {2, 5, 20, -1, 8, 15};
    // FLOP: P0 checks, P1 bets 30, P2 raises 90, P0 calls 30, P1 calls 60
    action_history[FLOP] = {0, 30, 90, 30, 60};
    // TURN: P0 checks, P1 checks, P2 bets 100, P0 folds
    action_history[TURN] = {0, 0, 100, -1};
    // RIVER: P1 checks, P2 bets 150, P1 calls 150
    action_history[RIVER] = {0, 150, 150};

    vector<int> current_stacks = {460, 240, 140, 500};
    
    RoundInfoSet original = createInfoSet(hand, community, starting_stacks, current_stacks, action_history);
    
    vector<byte> bytes = original.toBytes();
    RoundInfoSet restored = RoundInfoSet::fromBytes(bytes);
    
    // Verify canonical form cards
    EXPECT_EQ(original.getCanonicalFormCards(), restored.getCanonicalFormCards());
    
    // Verify starting stacks
    EXPECT_EQ(original.getStartingStacks(), restored.getStartingStacks());
    
    // Verify action history in detail
    const RoundActions& orig_history = original.getActionHistory();
    const RoundActions& rest_history = restored.getActionHistory();
    
    for (int street = PREFLOP; street <= RIVER; street++) {
        ASSERT_EQ(orig_history[street].size(), rest_history[street].size())
            << "Action count mismatch on street " << street;
        for (size_t action_idx = 0; action_idx < orig_history[street].size(); action_idx++) {
            EXPECT_EQ(orig_history[street][action_idx], rest_history[street][action_idx])
                << "Action mismatch on street " << street << " action " << action_idx;
        }
    }
    
    // Hash consistency
    InfoSetIdRep hasher;
    EXPECT_EQ(hasher(original), hasher(restored));
}

