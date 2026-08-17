#include "solver/mccfr/action_bucket.h"

ActionBucket::ActionBucket() {}

ActionBucket::~ActionBucket() {}

span<double> ActionBucket::getRegretValues(const CardsClusterKey& cards_key) {
    auto [it, inserted] = key_to_index_map_.try_emplace(cards_key, regret_values_.size());

    if (inserted) {
        regret_values_.resize(regret_values_.size() + n_action_options_);
    }

    size_t data_start = it->second;
    size_t data_end = data_start + n_action_options_;
    span<double> regret_values = span<double>(
        regret_values_.data() + data_start, data_end - data_start);

    return regret_values;
}