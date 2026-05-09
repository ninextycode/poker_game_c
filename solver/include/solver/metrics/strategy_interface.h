#pragma once

#include <vector>
#include "hand_data/stage.h"
#include "round_view/action_history.h"
#include "solver/metrics/cards_interface.h"

using namespace std;


struct StrategyEntry {
    const vector<double>& strategy;
    bool success;
};

template <CardsInterfaceConcept CI>
class StrategyInterface {
private:
    const static inline vector<double> empty_strategy_ = {};
    
public:
    virtual ~StrategyInterface() = default;
    virtual StrategyEntry getStrategy(
        Stage stage,
        const RoundActions& action_history,
        const CI& cards_interface
    ) = 0;

    const static inline StrategyEntry empty_strategy_entry_ = {
        empty_strategy_, false
    };
};
