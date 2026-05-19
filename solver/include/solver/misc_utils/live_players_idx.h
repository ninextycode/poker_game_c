#pragma once

#include <unordered_map>
#include <vector>

using namespace std;

/** Compact alive-player indexing: table `player_idx` -> dense `alive_idx` for `per_alive_[alive_idx]` storage. */
class LivePlayersIdx {
public:
    LivePlayersIdx(int n_players, vector<int> dead_players);

    int nPlayers() const { return n_players_; }

    int aIdx(int player_idx) const;
    int pIdx(int alive_idx) const;
    bool isAlive(int player_idx) const;
    bool isDead(int player_idx) const;
    size_t nAlive() const;
    size_t nDead() const;

    const vector<int>& alivePlayers() const { return alive_players_; }
    const vector<int>& deadPlayers() const { return dead_players_; }
    const vector<bool>& aliveMask() const { return is_alive_; }

    LivePlayersIdx() = default;
private:
    int n_players_;
    vector<int> dead_players_;
    vector<int> alive_players_;
    vector<bool> is_alive_;
    unordered_map<int, int> player_idx_to_alive_idx_;
};
