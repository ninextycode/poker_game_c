#pragma once

#include "round_view/round_infoset.h"
#include "round_view/round_view.h"
#include <optional>
#include <vector>

using namespace std;

class Round {
public:
    // players are ordered such that the last player is the button
    Round(const std::vector<int>& player_stacks, int small_blind, int big_blind);
    Round(const Round& other);
    Round& operator=(const Round& other);
    Round(Round&& other) noexcept;
    Round& operator=(Round&& other) noexcept;

    RoundView& view();
    const RoundView& view() const;
    const RoundInfoSetView& getCurrentPlayerInfoSetView() const;

private:
    RoundData data_;
    RoundView view_;
    optional<RoundInfoSetView> current_player_info_set_view_;
};
