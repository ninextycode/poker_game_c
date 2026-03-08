#include "hand_data/card.h"
#include <cctype>
#include <stdexcept>
#include <iostream>

using namespace std;

string Card::suits_order = "shcd";
string Card::ranks_order = "23456789tjqka";



Card::Card(uint8_t cardIdx) : Card(cardIdx / 4, cardIdx % 4) {

}

Card::Card(uint8_t r, uint8_t s) {
    if (!(0 <= r && r <= 12)) {
        throw invalid_argument(
            "Invalid rank: must be between 0 and 12"
        );
    }
    if (!(0 <= s && s <= 3)) {
        throw invalid_argument(
            "Invalid suit: must be between 0 and 3"
        );
    }
    
    rank = r;
    suit = s;
}

uint8_t Card::getRank() const {
    return rank;
}

uint8_t Card::getSuit() const {
    return suit;
}

uint8_t Card::getIndex() const {
    return uint8_t(*this);
}

Card::Card(const string& card_str) {
    if (card_str.length() != 2) {
        throw invalid_argument("Card string must be 2 characters");
    }
    rank = charToRank(card_str[0]);
    suit = charToSuit(card_str[1]);
}


Card::operator uint8_t() const {
    return rank * 4 + suit;
}

Card::operator string() const {
    string card_str;
    card_str += rankToChar(rank);
    card_str += suitToChar(suit);
    return card_str;
}

uint8_t Card::charToRank(char c) {
    char c_low = std::tolower(c);
    for (size_t i = 0; i < ranks_order.length(); i++) {
        if (ranks_order[i] == c_low) {
            return i;
        }
    }
    throw std::invalid_argument("Invalid suit");
}


uint8_t Card::charToSuit(char c) {
    char c_low = std::tolower(c);
    for (size_t i = 0; i < suits_order.length(); i++) {
        if (suits_order[i] == c_low) {
            return i;
        }
    }
    throw std::invalid_argument("Invalid suit");
}

char Card::rankToChar(uint8_t r) {
    return std::toupper(ranks_order[r]);
}

char Card::suitToChar(uint8_t s) {
    return suits_order[s];
}


string Card::cardIndexToString(uint8_t cardIdx) {
    return string(Card(cardIdx));
}

uint8_t Card::cardStringToIndex(const string& card_str) {
    return uint8_t(Card(card_str));
}

ostream& operator<<(ostream& os, const Card& card) {
    os << string(card);
    return os;
}


uint64_t Card::cardToBitMask(const Card& card) {
    return Card::cardIndexToBitMask(uint8_t(card));
}

uint64_t Card::cardIndexToBitMask(uint8_t card_idx) {
    return 1ull << card_idx;
}