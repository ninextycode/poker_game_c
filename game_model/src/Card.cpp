#include "game_model/Card.h"
#include <cctype>
#include <stdexcept>


string Card::suits_order = "shcd";
string Card::ranks_order = "23456789tjqka";

Card::Card(int cardIdx) {
    rank = cardIdx / 4;
    suit = cardIdx % 4;
}


Card::Card(int r, int s) :
    rank(r), suit(s) {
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
