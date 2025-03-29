#ifndef GAME_MODEL_CARD_H
#define GAME_MODEL_CARD_H

#include <vector>
#include <array>
#include <string>


using namespace std;


class Card {
public:
    Card(int cardIdx);
    Card(int r, int s);
    
    int getRank() const;
    int getSuit() const;
    
    operator int() const;
    operator string() const;

    Card(const string& card_str);

    static string cardIndexToString(int cardIdx);
    static int cardStringToIndex(const string& card_str);
private:

    static int charToRank(char c);
    static int charToSuit(char c);
    static char rankToChar(int r);
    static char suitToChar(int s);

    static string suits_order;
    static string ranks_order;
    int rank;  // 0-12 (2 to Ace)
    int suit;  // 0-3 (s,h,c,d)
};


#endif  // GAME_MODEL_CARD_H