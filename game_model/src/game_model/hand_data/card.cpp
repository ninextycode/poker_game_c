#include "game_model/hand_data/card.h"
#include <cctype>
#include <stdexcept>
#include <iostream>

using namespace std;

string Card::suits_order = "shcd";
string Card::ranks_order = "23456789tjqka";



Card::Card(int cardIdx) : Card(cardIdx / 4, cardIdx % 4) {

}

Card::Card(int r, int s) {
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

int Card::getRank() const {
    return rank;
}

int Card::getSuit() const {
    return suit;
}

int Card::getIndex() const {
    return (int) (*this);
}

Card::Card(const string& card_str) {
    if (card_str.length() != 2) {
        throw invalid_argument("Card string must be 2 characters");
    }
    rank = charToRank(card_str[0]);
    suit = charToSuit(card_str[1]);
}


Card::operator int() const {
    return rank * 4 + suit;
}

Card::operator string() const {
    string card_str;
    card_str += rankToChar(rank);
    card_str += suitToChar(suit);
    return card_str;
}

int Card::charToRank(char c) {
    char c_low = std::tolower(c);
    for (size_t i = 0; i < ranks_order.length(); i++) {
        if (ranks_order[i] == c_low) {
            return i;
        }
    }
    throw std::invalid_argument("Invalid suit");
}


int Card::charToSuit(char c) {
    char c_low = std::tolower(c);
    for (size_t i = 0; i < suits_order.length(); i++) {
        if (suits_order[i] == c_low) {
            return i;
        }
    }
    throw std::invalid_argument("Invalid suit");
}

char Card::rankToChar(int r) {
    return std::toupper(ranks_order[r]);
}

char Card::suitToChar(int s) {
    return suits_order[s];
}


string Card::cardIndexToString(int cardIdx) {
    return string(Card(cardIdx));
}

int Card::cardStringToIndex(const string& card_str) {
    return int(Card(card_str));
}

ostream& operator<<(ostream& os, const Card& card) {
    os << string(card);
    return os;
}


uint64_t Card::cardToBitMask(const Card& card) {
    return Card::cardIndexToBitMask(card);
}

uint64_t Card::cardIndexToBitMask(int card_idx) {
    return 1ull << card_idx;
}