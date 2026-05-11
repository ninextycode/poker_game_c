#include "solver/misc_utils/alive_players_idx.h"

#include <algorithm>
#include <stdexcept>

using namespace std;

AlivePlayersIdx::AlivePlayersIdx(int n_players, vector<int> dead_players)
    : n_players_(n_players),
      dead_players_(std::move(dead_players)),
      alive_players_(),
      is_alive_(n_players_, true),
      player_idx_to_alive_idx_()
{
    std::sort(dead_players_.begin(), dead_players_.end());

    if (n_players <= 0) {
        throw invalid_argument("AlivePlayersIdx: n_players must be greater than 0");
    }
    for (int s : dead_players_) {
        is_alive_[s] = false;
    }
    int alive_idx = 0;
    for (int i = 0; i < n_players_; ++i) {
        if (!is_alive_[i]) { continue; }
        alive_players_.push_back(i);
        player_idx_to_alive_idx_[i] = alive_idx++;
    }
}

int AlivePlayersIdx::aIdx(int player_idx) const {
    return player_idx_to_alive_idx_.at(player_idx);
}

bool AlivePlayersIdx::isAlive(int player_idx) const {
    return player_idx >= 0 && player_idx < n_players_ && is_alive_[player_idx];
}

bool AlivePlayersIdx::isDead(int player_idx) const {
    return player_idx >= 0 && player_idx < n_players_ && !is_alive_[player_idx];
}

int AlivePlayersIdx::nAlive() const {
    return static_cast<int>(alive_players_.size());
}

int AlivePlayersIdx::nDead() const {
    return static_cast<int>(dead_players_.size());
}