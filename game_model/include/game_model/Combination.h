#ifndef GAME_MODEL_COMBINATION_H
#define GAME_MODEL_COMBINATION_H 

#include <string>
#include <vector>
#include "game_model/Card.h"
#include "game_model/hand_data/Hand.h"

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
    static Combination calculateCombination(const vector<int>& cards);
    static vector<Combination> calculateCombinations(
        const vector<int>& community_cards, const vector<Hand>& player_hands
    );
    static string combinationTypeToString(CombinationType type);

    CombinationType getType();
    const vector<int>& getKickers() const;

    static Combination folded();

    Combination(CombinationType type, const vector<int>& kickers);
    ~Combination() {};

    operator string() const;

private:
    CombinationType type;
    vector<int> kickers;

    static vector<int> findStraight(const vector<int>& sorted_cards);
};


#endif // GAME_MODEL_COMBINATION_H