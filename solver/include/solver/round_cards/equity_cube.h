#pragma once

#include "solver/round_cards/cube_indexing.h"   
#include <xtensor/containers/xarray.hpp>

using namespace std;


class FixedPlayersEquityCube;

class AllMatchupsEquityCube {
public:
    AllMatchupsEquityCube(
        const vector<optional<HandRange>>& ranges,
        const vector<uint8_t>& dead_cards = {}
    );
    ~AllMatchupsEquityCube() = default;
    
    span<double> getEquity(const vector<Hand>& hands) const;
private:
    unordered_map<uint64_t, FixedPlayersEquityCube> matchup_id_to_cube_map_;
};

class FixedPlayersEquityCube {
public:
    FixedPlayersEquityCube(
        const vector<optional<HandRange>>& ranges,
        const vector<size_t>& player_idxs,
        const vector<uint8_t>& community_cards,
        const vector<uint8_t>& dead_cards = {}
    );
    
    span<double> getEquity(const vector<Hand>& hands) const;

    void precomputeEquity();

    xt::xarray<double> getEquityData() const;
private:
    bool is_filled_ = false;
    shared_ptr<CubeIndexing> cube_indexing_;
    // first n dimentions correspond to the alive players
    // last dimension corresponds to the vector of equities for each player 
    // except the last player, which equals to 1 - the sum of the other players' equities
    xt::xarray<double> player_equity_cubes_;
};