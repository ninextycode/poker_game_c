#include "round_view/round.h"
#include <utility>


Round::Round(
    const std::vector<int>& player_stacks,
    int small_blind,
    int big_blind
) :
    data_(),
    view_(data_)
{

    view_.initRoundData(player_stacks, small_blind, big_blind);

    
    int current_player_idx = view_.getCurrentPlayerIdx();
    if (current_player_idx == -1) {
        current_player_info_set_view_ = std::nullopt;
    } else {
        current_player_info_set_view_ = RoundInfoSetView(view_);
    }
}

Round::Round(const Round& other)
    : data_(other.data_),
      view_(data_) {
    int current_player_idx = view_.getCurrentPlayerIdx();
    if (current_player_idx == -1) {
        current_player_info_set_view_ = std::nullopt;
    } else {
        current_player_info_set_view_ = RoundInfoSetView(view_);
    }
}

Round& Round::operator=(const Round& other) {
    if (this == &other) {
        return *this;
    }
    data_ = other.data_;
    view_.bind(data_);
    int current_player_idx = view_.getCurrentPlayerIdx();
    if (current_player_idx != -1) {
        current_player_info_set_view_ = RoundInfoSetView(view_);
    } else {
        current_player_info_set_view_ = std::nullopt;
    }
    return *this;
}

Round::Round(Round&& other) noexcept
    : data_(std::move(other.data_)),
      view_(data_),
      current_player_info_set_view_(std::nullopt) {
    int current_player_idx = view_.getCurrentPlayerIdx();
    if (current_player_idx != -1) {
        current_player_info_set_view_ = RoundInfoSetView(view_);
    }
}

Round& Round::operator=(Round&& other) noexcept {
    if (this != &other) {
        data_ = std::move(other.data_);
        view_.bind(data_);
        int current_player_idx = view_.getCurrentPlayerIdx();
        if (current_player_idx == -1) {
            current_player_info_set_view_ = std::nullopt;
        } else {
            current_player_info_set_view_ = RoundInfoSetView(view_);
        }
    }
    return *this;
}

RoundView& Round::view() {
    return view_;
}

const RoundView& Round::view() const {
    return view_;
}

const RoundInfoSetView& Round::getCurrentPlayerInfoSetView() const {
    return *current_player_info_set_view_;
}
