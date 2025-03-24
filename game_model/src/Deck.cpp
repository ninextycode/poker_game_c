#include "game_model/Deck.h"
#include <random>
#include <algorithm>
#include <stdexcept>


Deck::Deck(unsigned seed, int size): 
    size(size),
    cards(size),
    rd(),
    gen(seed > 0 ? seed : rd()) 
{    
    // Initialize cards with values 0 to size-1
    for (int i = 0; i < size; i++) {
        cards[i] = i;
    }
}

Deck::~Deck() {
}

void Deck::shuffle() {
    std::shuffle(cards.begin(), cards.end(), gen);
}

void Deck::destroyCard(int card) {
    for (size_t i = 0; i < cards.size(); i++) {
        if (cards[i] == card) {
            cards[i] = -1;
        }
    }
    throw runtime_error("Card " + to_string(card) + " does not exist");
}

int Deck::drawCard() {
    while (cards.size() > 0 && cards.back() == -1) {
        cards.pop_back();
    }

    if (cards.size() == 0) {
        throw runtime_error("No more cards in deck");
    }
    
    int card = cards.back();
    cards.pop_back();
    return card;
}

void Deck::reset() {
    cards.clear();
    for (int i = 0; i < size; i++) {
        cards.push_back(i);
    }
}
