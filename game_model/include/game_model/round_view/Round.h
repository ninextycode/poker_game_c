#pragma once

#include "game_model/round_view/RoundView.h"
#include <memory>
#include <vector>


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

private:
    RoundData data_;
    std::unique_ptr<RoundView> view_;
};
