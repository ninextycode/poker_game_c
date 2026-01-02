#include "game_model/round_view/Round.h"
#include <stdexcept>
#include <utility>


Round::Round(
    const std::vector<int>& player_stacks,
    int small_blind,
    int big_blind
) :
    data_(),
    view_(nullptr)
{
    if (player_stacks.empty()) {
        throw std::invalid_argument("Round requires at least one player");
    }

    for (int stack : player_stacks) {
        if (stack <= 0) {
            throw std::invalid_argument("Player stack must be positive");
        }
    }

    data_.stage_ = PREFLOP;
    data_.n_players_ = static_cast<int>(player_stacks.size());
    data_.n_players_not_folded_ = static_cast<int>(player_stacks.size());
    data_.small_blind_ = small_blind;
    data_.big_blind_ = big_blind;

    data_.players_.clear();
    for (int stack : player_stacks) {
        data_.players_.emplace_back(stack);
    }

    data_.winning_pots_.clear();
    data_.hand_ranks_.assign(data_.n_players_, -1);

    data_.current_player_idx_ = 0;
    data_.end_player_idx_ = 1;
    data_.small_blind_idx_ = 0;
    data_.big_blind_idx_ = 1;

    if (data_.n_players_ == 2) {
        data_.current_player_idx_ = 1;
        data_.small_blind_idx_ = 1;
        data_.big_blind_idx_ = 0;
        data_.end_player_idx_ = 0;
    }

    data_.to_call_ = data_.big_blind_;
    data_.min_raise_to_ = 2 * data_.big_blind_;
    data_.need_small_blind_ = true;
    data_.need_big_blind_ = true;

    data_.current_round_player_bets_.assign(data_.n_players_, 0);
    data_.prev_rounds_player_bets_.assign(data_.n_players_, 0);
    data_.total_player_bets_.assign(data_.n_players_, 0);

    data_.community_cards_.clear();
    data_.n_hands_dealt_ = 0;

    data_.last_possible_raiser_idx_ = -1;
    data_.only_call_possible_ = false;

    view_ = std::make_unique<RoundView>(data_);
}

Round::Round(const Round& other)
    : data_(other.data_),
      view_(std::make_unique<RoundView>(data_)) {
}

Round& Round::operator=(const Round& other) {
    if (this != &other) {
        data_ = other.data_;
        view_ = std::make_unique<RoundView>(data_);
    }
    return *this;
}

Round::Round(Round&& other) noexcept
    : data_(std::move(other.data_)),
      view_(std::make_unique<RoundView>(data_)) {
}

Round& Round::operator=(Round&& other) noexcept {
    if (this != &other) {
        data_ = std::move(other.data_);
        view_ = std::make_unique<RoundView>(data_);
    }
    return *this;
}

RoundView& Round::view() {
    return *view_;
}

const RoundView& Round::view() const {
    return *view_;
}
