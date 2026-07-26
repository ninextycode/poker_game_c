#pragma once

#include "community_cards.h"
#include "hand_data/hand.h"
#include "solver/round_cards/cards_data_interface.h"
#include <array>
#include <cstdint>
#include <span>

using namespace std;

class DefaultEquityLookup : public IPlayerEquityLookup {
public:
    DefaultEquityLookup(
        span<const Hand> hands_by_seat,
        span<const uint8_t> community_cards_for_stage,
        const IEquityMap& equity_map
    );

    double getEquity(
        int equity_player_seat,
        span<const int> pot_player_seats
    ) const override;

private:
    static constexpr int kMaxSeats = 9;

    array<Hand, kMaxSeats> hands_by_seat_{};
    size_t n_seats_ = 0;
    CommunityCards community_cards_for_stage_;
    const IEquityMap& equity_map_;
};
