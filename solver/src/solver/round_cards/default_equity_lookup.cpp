#include "solver/round_cards/default_equity_lookup.h"

#include <algorithm>
#include <bit>
#include <stdexcept>
#include <vector>

using namespace std;

namespace {

constexpr int kMaxSeats = 9;

uint16_t potPlayersMaskFromSeats(span<const int> pot_player_seats) {
    uint16_t mask = 0;
    for (int seat : pot_player_seats) {
        if (seat < 0 || seat >= kMaxSeats) {
            throw invalid_argument(
                "player equity lookup: pot seat index out of range"
            );
        }
        uint16_t bit = uint16_t(1) << seat;
        if (mask & bit) {
            throw invalid_argument(
                "player equity lookup: duplicate pot seat"
            );
        }
        mask |= bit;
    }
    if (popcount(mask) < 2) {
        throw invalid_argument(
            "player equity lookup: pot must contain at least two players"
        );
    }
    return mask;
}

void validateEquityPlayerInPot(int equity_player_seat, uint16_t pot_players_mask) {
    if (equity_player_seat < 0 || equity_player_seat >= kMaxSeats) {
        throw invalid_argument(
            "player equity lookup: equity player seat out of range"
        );
    }
    if ((pot_players_mask & (uint16_t(1) << equity_player_seat)) == 0) {
        throw invalid_argument(
            "player equity lookup: equity player not in pot"
        );
    }
}

void copyHandsBySeat(
    span<const Hand> hands_by_seat,
    array<Hand, kMaxSeats>& out_hands,
    size_t& out_n_seats
) {
    if (hands_by_seat.size() > kMaxSeats) {
        throw invalid_argument(
            "player equity lookup: at most nine seats supported"
        );
    }
    out_n_seats = hands_by_seat.size();
    out_hands.fill(EMPTY_HAND);
    for (size_t seat = 0; seat < out_n_seats; ++seat) {
        out_hands[seat] = hands_by_seat[seat];
    }
}

vector<int> canonicalPotSeatsFromMask(uint16_t pot_players_mask) {
    vector<int> seats;
    seats.reserve(popcount(pot_players_mask));
    for (int seat = 0; seat < kMaxSeats; ++seat) {
        if (pot_players_mask & (uint16_t(1) << seat)) {
            seats.push_back(seat);
        }
    }
    return seats;
}

}  // namespace

DefaultEquityLookup::DefaultEquityLookup(
    span<const Hand> hands_by_seat,
    span<const uint8_t> community_cards_for_stage,
    const IEquityMap& equity_map
) :
    community_cards_for_stage_(community_cards_for_stage),
    equity_map_(equity_map)
{
    copyHandsBySeat(hands_by_seat, hands_by_seat_, n_seats_);
}

double DefaultEquityLookup::getEquity(
    int equity_player_seat,
    span<const int> pot_player_seats
) const {
    uint16_t pot_players_mask = potPlayersMaskFromSeats(pot_player_seats);
    validateEquityPlayerInPot(equity_player_seat, pot_players_mask);

    vector<int> canonical_seats = canonicalPotSeatsFromMask(pot_players_mask);
    span<const uint8_t> board = community_cards_for_stage_;

    if (canonical_seats.size() == 2) {
        const Hand& first_hand = hands_by_seat_[canonical_seats[0]];
        const Hand& second_hand = hands_by_seat_[canonical_seats[1]];
        if (first_hand == EMPTY_HAND || second_hand == EMPTY_HAND) {
            throw logic_error(
                "DefaultPlayerEquityLookup::getEquity: empty hand for pot player"
            );
        }
        double first_eq = equity_map_.getEquityFirstPlayer(
            first_hand, second_hand, board
        );
        return equity_player_seat == canonical_seats[0] ? first_eq : 1.0 - first_eq;
    }

    array<Hand, kMaxSeats> pot_hands{};
    size_t n_pot_players = canonical_seats.size();
    for (size_t i = 0; i < n_pot_players; ++i) {
        const Hand& hand = hands_by_seat_[canonical_seats[i]];
        if (hand == EMPTY_HAND) {
            throw logic_error(
                "DefaultPlayerEquityLookup::getEquity: empty hand for pot player"
            );
        }
        pot_hands[i] = hand;
    }

    auto seat_it = ranges::find(canonical_seats, equity_player_seat);
    size_t pot_player_index = seat_it - canonical_seats.begin();
    return equity_map_.getEquity(
        span<const Hand>(pot_hands.data(), n_pot_players),
        board,
        pot_player_index
    );
}
