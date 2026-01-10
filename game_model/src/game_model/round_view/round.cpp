#include "game_model/round_view/round.h"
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
}

Round::Round(const Round& other)
    : data_(other.data_),
      view_(data_) {
}

Round& Round::operator=(const Round& other) {
    if (this != &other) {
        data_ = other.data_;
        view_.bind(data_);
    }
    return *this;
}

Round::Round(Round&& other) noexcept
    : data_(std::move(other.data_)),
      view_(data_) {
}

Round& Round::operator=(Round&& other) noexcept {
    if (this != &other) {
        data_ = std::move(other.data_);
        view_.bind(data_);
    }
    return *this;
}

RoundView& Round::view() {
    return view_;
}

const RoundView& Round::view() const {
    return view_;
}
