#pragma once

#include <vector>

using namespace std;


class Pot {
public:
    Pot() = default;
    Pot(const vector<int>& players, int amount);
    vector<int> players;
    int amount = 0;

    bool operator==(const Pot& other) const {
        return players == other.players && amount == other.amount;
    }
};


struct PotEquity {
    Pot pot;
    vector<double> equity;
};