#include "game_model/dealer.h"


SimpleDealer::SimpleDealer(unsigned seed): 
    deck(seed) {
    deck.shuffle();
}

SimpleDealer::~SimpleDealer() = default;

Hand SimpleDealer::dealHand(const string& player_name) {
    // Deal two cards to the player
    Hand hand;
    hand[0] = deck.drawCard();
    hand[1] = deck.drawCard();
    return hand;
}

array<int, 3> SimpleDealer::dealFlop() {
    array<int, 3> flop;
    flop[0] = deck.drawCard();
    flop[1] = deck.drawCard();
    flop[2] = deck.drawCard();
    return flop;
}

int SimpleDealer::dealTurn() {
    return deck.drawCard();
}

int SimpleDealer::dealRiver() {
    return deck.drawCard();
}

void SimpleDealer::reset() {
    deck.reset();
    deck.shuffle();
}