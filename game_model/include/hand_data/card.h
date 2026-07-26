#pragma once

#include <string>
#include <cstdint>


using namespace std;


class Card {
public:
    static constexpr uint8_t NOT_SET = 0xff;
                             
    Card(uint8_t card_idx);
    Card(uint8_t r, uint8_t s);
    
    uint8_t getRank() const;
    uint8_t getSuit() const;
    uint8_t getIndex() const;
    
    operator uint8_t() const;
    operator string() const;
    friend ostream& operator<<(ostream& os, const Card& card);

    Card(const string& card_str);

    static string cardIndexToString(uint8_t card_idx);
    static uint8_t cardStringToIndex(const string& card_str);
    static uint64_t cardToBitMask(const Card& card);
    static uint64_t cardIndexToBitMask(uint8_t card_idx);

    static uint8_t charToRank(char c);
    static uint8_t charToSuit(char c);
    static char rankToChar(uint8_t r);
    static char suitToChar(uint8_t s);
private:
    static constexpr string suits_order = "shcd";
    static constexpr string ranks_order = "23456789tjqka";

    uint8_t rank;  // 0-12 (2 to Ace)
    uint8_t suit;  // 0-3 (s,h,c,d)
};
