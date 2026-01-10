#pragma once

#include <vector>
#include <string>

using namespace std;

class SPot {
public:
    // players who contributed to the pot
    // alternatively, those who won and are sharing the pot
    vector<string> players;
    // amount of chips in the pot  
    int amount = 0;
};
