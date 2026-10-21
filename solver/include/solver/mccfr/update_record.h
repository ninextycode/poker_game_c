#pragma once

#include "solver/straregy_key/action_key_registry.h"
#include "solver/straregy_key/cards_key_registry.h"

#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

using namespace std;

namespace hollow_mccfr {

struct StrategyDelta {
    vector<double> regret_delta;
    vector<double> cumulative_strategy_delta;
    StrategyDelta() = default;

    StrategyDelta(size_t n_actions)
        : regret_delta(n_actions, 0.0),
          cumulative_strategy_delta(n_actions, 0.0) {}

    void resize(size_t n_actions) {
        regret_delta.resize(n_actions);
        cumulative_strategy_delta.resize(n_actions);
    }
};

struct UpdateRecord {
    // action_key_id and cards_key_id together form the same information unit as the single StrategyKey
    uint32_t action_key_id = ActionKeyRegistry::INVALID_ID;
    // CardsKeyId is resolved once per deal by the worker through CardsKeyRegistry,
    // so the merge step is a pure indexed call and does not use "key" objects
    uint32_t cards_key_id = CardsKeyRegistry::INVALID_ID;

    StrategyDelta update;

    UpdateRecord(uint32_t action_key_id_in, uint32_t cards_key_id_in, StrategyDelta update_in) :
        action_key_id(action_key_id_in),
        cards_key_id(cards_key_id_in),
        update(std::move(update_in))
    {}

    UpdateRecord(uint32_t action_key_id_in, uint32_t cards_key_id_in, size_t n_actions) :
        action_key_id(action_key_id_in),
        cards_key_id(cards_key_id_in),
        update(n_actions)
    {}
};

}  // namespace hollow_mccfr
