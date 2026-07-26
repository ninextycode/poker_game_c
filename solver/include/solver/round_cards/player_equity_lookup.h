#pragma once

#include "solver/round_cards/cards_data_interface.h"
#include <span>

using namespace std;

class HeadsUpPlayerEquityLookup : public IPlayerEquityLookup {
public:
    HeadsUpPlayerEquityLookup(
        int first_seat,
        int second_seat,
        double first_player_equity
    );

    double getEquity(
        int equity_player_seat,
        span<const int> pot_player_seats
    ) const override;

private:
    int first_seat_ = 0;
    int second_seat_ = 0;
    double first_player_equity_ = 0.0;
};
