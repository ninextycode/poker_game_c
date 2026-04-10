#pragma once

#include <vector>

using namespace std;


template<typename T = int>
class Pot {
public:
    Pot() = default;
    Pot(const vector<int>& players, T amount)
        : players(players), amount(amount) {}
    vector<int> players;
    T amount = 0;

    bool operator==(const Pot& other) const {
        return players == other.players && amount == other.amount;
    }
};


struct PotEquity {
    Pot<> pot;
    vector<double> equity;
};