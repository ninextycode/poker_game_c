#pragma once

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
