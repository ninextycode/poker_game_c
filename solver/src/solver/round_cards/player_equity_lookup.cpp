#include "solver/round_cards/player_equity_lookup.h"

#include <stdexcept>

using namespace std;

HeadsUpPlayerEquityLookup::HeadsUpPlayerEquityLookup(
    int first_seat,
    int second_seat,
    double first_player_equity
) :
    first_seat_(first_seat),
    second_seat_(second_seat),
    first_player_equity_(first_player_equity)
{}

double HeadsUpPlayerEquityLookup::getEquity(
    int equity_player_seat,
    span<const int> /* pot_player_seats - unused */
) const {
    if (equity_player_seat == first_seat_) {
        return first_player_equity_;
    }
    if (equity_player_seat == second_seat_) {
        return 1.0 - first_player_equity_;
    }
    throw invalid_argument(
        "HeadsUpPlayerEquityLookup: equity player not in pot"
    );
}
