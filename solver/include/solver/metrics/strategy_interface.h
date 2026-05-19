#pragma once

#include <vector>
#include "hand_data/hand.h"
#include "hand_data/stage.h"
#include "round_view/action_history.h"

using namespace std;

class StrategyInterface {
public:
    virtual ~StrategyInterface() = default;
    
    virtual optional<vector<double>> getStrategy(
        Stage stage,
        int player_index,
        const Hand& hand,
        const vector<uint8_t>& community_cards,
        const RoundActions& action_history
    ) = 0;
};


class EmptyPolicyStrategy : public StrategyInterface {
public:
    optional<vector<double>> getStrategy(
        Stage /*stage*/,
        int /*player_index*/,
        const Hand& /*hand*/,
        const vector<uint8_t>& /*community_cards*/,
        const RoundActions& /*action_history*/
    ) override {
        return nullopt;
    }
};
    

