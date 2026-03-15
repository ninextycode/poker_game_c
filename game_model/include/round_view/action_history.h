#pragma once

#include <array>
#include <vector>

using namespace std;

using OnePlayerStreetActions = vector<int>;
using OnePlayerRoundActions = array<OnePlayerStreetActions, 4>;  // PREFLOP, FLOP, TURN, RIVER
using AllPlayersRoundActions = vector<OnePlayerRoundActions>;

inline AllPlayersRoundActions initialRoundActionHistory(int n_players) {
    return AllPlayersRoundActions(n_players);
}


using OneStreetActions = vector<int>;
using RoundActions = array<OneStreetActions, 4>;  // PREFLOP, FLOP, TURN, RIVER

inline RoundActions initialRoundActions() {
    return RoundActions({{}, {}, {}, {}}); // empty actions for all stages
}