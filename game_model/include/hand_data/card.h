#pragma once

#include <vector>
#include <array>
#include <string>
#include <cstdint>


using namespace std;


class Card {
public:
    Card(int card_idx);
    Card(int r, int s);
    
    int getRank() const;
    int getSuit() const;
    int getIndex() const;
    
    operator int() const;
    operator string() const;
    friend ostream& operator<<(ostream& os, const Card& card);

    Card(const string& card_str);

    static string cardIndexToString(int card_idx);
    static int cardStringToIndex(const string& card_str);
    static uint64_t cardToBitMask(const Card& card);
    static uint64_t cardIndexToBitMask(int card_idx);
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