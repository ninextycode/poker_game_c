#ifndef GAME_MODEL_HAND_DATA_POT_H
#define GAME_MODEL_HAND_DATA_POT_H

#include <vector>
#include <string>

using namespace std;


class Pot {
public:
    Pot() = default;
    Pot(const vector<int>& players, int amount);
    vector<int> players;
    int amount = 0;
};




#endif  // GAME_MODEL_HAND_DATA_POT_H