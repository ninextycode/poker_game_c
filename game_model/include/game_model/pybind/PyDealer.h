#ifndef GAME_MODEL_PYBIND_PYDEALER_H
#define GAME_MODEL_PYBIND_PYDEALER_H

#include "game_model/Dealer.h"

using namespace std;

// avoid templates in pybind11
using flop_cards = array<int, 3>;


class PyDealer : public IDealer {
public:
    using IDealer::IDealer;
    Hand dealHand(const string& player_name) override;
    flop_cards dealFlop() override;
    int dealTurn() override;
    int dealRiver() override;
    void reset() override;
};

#endif  // GAME_MODEL_PYBIND_PYDEALER_H