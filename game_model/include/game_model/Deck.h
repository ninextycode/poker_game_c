#ifndef GAME_MODEL_DECK_H
#define GAME_MODEL_DECK_H

#include <vector>
#include <random>

using namespace std;

class Deck {
public:
    Deck(unsigned seed = 0, int size = 52);
    ~Deck();
    void shuffle();
    void destroyCard(int card);
    int drawCard();
    void reset();
private:
    int size;
    vector<int> cards;
    random_device rd;
    mt19937 gen;
};

#endif  // GAME_MODEL_DECK_H