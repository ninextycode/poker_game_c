#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include "hand_data/hand.h"

using namespace std;


enum CombinationType {
    FOLDED,
    HIGH_CARD,
    PAIR,
    TWO_PAIR,
    THREE_OF_A_KIND,
    STRAIGHT,
    FLUSH,
    FULL_HOUSE,
    FOUR_OF_A_KIND,
    STRAIGHT_FLUSH,
    ROYAL_FLUSH
};


class Combination {
public:
    static CombinationType ompEvalRankToCombinationType(int ompeval_rank);
    static Combination calculateCombination(const vector<uint8_t>& cards);
    static vector<Combination> calculateCombinations(
        const vector<uint8_t>& community_cards, const vector<Hand>& player_hands
    );
    static string combinationTypeToString(CombinationType type);

    CombinationType getType();
    const vector<uint8_t>& getKickers() const;

    static Combination folded();

    Combination(CombinationType type, const vector<uint8_t>& kickers);
    ~Combination() {};

    operator string() const;

private:
    CombinationType type;
    vector<uint8_t> kickers;

    static vector<uint8_t> findStraight(const vector<uint8_t>& sorted_cards);
};
