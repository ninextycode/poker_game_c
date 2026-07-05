#pragma once

#include <vector>
#include <random>

using namespace std;


// TODO class is unoptimized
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
