#include "solver/mccfr/hollow_mccfr.h"


// ========================================================
// HollowMCCFR
// ========================================================

RNGVariant HollowMCCFR::makeRNG(RNGType type) {
    uint64_t seed = std::random_device{}();
    switch (type) {
        case RNGType::SplitMix64:  return rng::SplitMix64{seed};
        case RNGType::MinstdRand:  return rng::MinstdRand{seed};
        case RNGType::MT19937:     return rng::MT19937{seed};
        case RNGType::MT19937_64:  return rng::MT19937_64{seed};
    }
    return rng::SplitMix64{seed};
}

HollowMCCFR::HollowMCCFR(
    shared_ptr<HollowActionNode> root_node,
    int n_players,
    shared_ptr<CFRData<SKey>> cfr_regred_data,
    RNGType rng_type
) :
    root_node_(root_node),
    cfr_regred_data_(cfr_regred_data),
    rng_(makeRNG(rng_type)),
    n_players_(n_players)
{
}

void HollowMCCFR::run() {
    for (int i = 0; i < n_players_; i++) {
        PlayerMCCFR player(root_node_, i, *cfr_regred_data_, rng_);
        player.run();
    }
}

HollowMCCFR::PlayerMCCFR::PlayerMCCFR(
    shared_ptr<HollowActionNode> root_node,
    int player_idx,
    CFRData<SKey>& cfr_regred_data,
    RNGVariant& rng
) : 
    root_node_(root_node),
    player_idx_(player_idx),
    cfr_regred_data_(cfr_regred_data),
    rng_(rng)
{
}

int HollowMCCFR::PlayerMCCFR::sampleAction(const vector<double>& strategy) {
    double r = std::visit([](auto& rng) { return rng.uniform01(); }, rng_);
    for (size_t i = 0; i < strategy.size() - 1; ++i) {
        r -= strategy[i];
        if (r < 0.0) return int(i);
    }
    return int(strategy.size()) - 1;
}

void HollowMCCFR::PlayerMCCFR::run() {
    nodes_to_visit_stack_.clear();

    // Legacy performance trade-off: RegretData no longer stores normalized strategy
    // caches, keeping every infoset smaller for the active parallel solver. This
    // abandoned traversal normalizes into a new vector on demand and may therefore
    // allocate/recompute more often than the former cached-reference implementation.
    SKey root_node_key = root_node_->getStrategyKey();
    auto [root_regret_it, _] = cfr_regred_data_.regret_data_.try_emplace(
        root_node_key,
        root_node_->getChildren().size()  // constructor argument for RegretData
    );
    RegretData& regret_data = root_regret_it->second;
    vector<double> strategy = regret_data.getRegretSumStrategy();

    nodes_to_visit_stack_.push_back({root_node_, 1.0, {}, strategy, NO_PARENT, 0.0});

    while (!nodes_to_visit_stack_.empty()) {
        processNode();
    }
}

void HollowMCCFR::PlayerMCCFR::processNode() {
    auto& node_data = nodes_to_visit_stack_.back();
    if (node_data.node->isTerminal()) {
        processTerminalNode();
    } else {
        auto action_node = static_pointer_cast<HollowActionNode>(node_data.node);
        if (action_node->getCurrentPlayer() == player_idx_) {
            processPlayerNode();
        } else {
            processOpponentNode();
        }
    }
}

void HollowMCCFR::PlayerMCCFR::processTerminalNode() {
    auto& node_data = nodes_to_visit_stack_.back();
    auto terminal = static_pointer_cast<HollowTerminalNode>(node_data.node);
    double player_utility = terminal->getRoundEV()[player_idx_];

    finalizeNode(player_utility);
}

void HollowMCCFR::PlayerMCCFR::processPlayerNode() {
    int my_idx = nodes_to_visit_stack_.size() - 1;
    auto& node_data = nodes_to_visit_stack_[my_idx];
    auto action_node = static_pointer_cast<HollowActionNode>(node_data.node);
    SKey node_key = action_node->getStrategyKey();
    const vector<shared_ptr<HollowRoundNode>>& children = action_node->getChildren();

    auto [regret_it, _] = cfr_regred_data_.regret_data_.try_emplace(
        node_key,
        children.size()  // constructor argument for RegretData
    );
    RegretData& regret_data = regret_it->second;
    vector<double> strategy = regret_data.getRegretSumStrategy();

    if (node_data.children_probabilities.empty()) {
        // initialize children probabilities
        node_data.children_probabilities = strategy;
    }

    size_t next_child_idx = node_data.children_values.size();

    if (next_child_idx < children.size()) {
        // go deeper in the tree
        double child_probability = strategy[next_child_idx];
        double child_reach_probability = 
            node_data.active_player_reach_probability * child_probability;
        nodes_to_visit_stack_.push_back({
            action_node->getChildByIndex(next_child_idx),
            child_reach_probability,
            {},
            {},
            my_idx,
            child_probability
        });

    } else {
        // The main MCCFR compute code

        // What CFR is supposed to accumulate?
        // At iteration t, CFR:
        // - Computes the current strategy σ^t from regret sums R^t
        // - Uses sigma^t during the traversal
        // - Adds sigma^t (weighted by reach) to the cumulative/average strategy
        // - Updates regrets to R^{t+1}
        // The average strategy should track 
        // what was actually played this iteration — sigma^t 
        // not the strategy you get after applying this iteration’s regret update


        // Accumulate the played strategy (sigma^t) before updating regrets,
        // otherwise accumulateStrategy would derive sigma^{t+1} from the new regret sums.

        vector<double> strategy_delta(strategy.size());
        for (size_t i = 0; i < strategy.size(); i++) {
            strategy_delta[i] =
                strategy[i] * node_data.active_player_reach_probability;
        }
        regret_data.accumulateStrategyDelta(strategy_delta);

        // ====================================================================

        double node_value = 0;
        const vector<double>& children_values = node_data.children_values;
        for (size_t i = 0; i < children.size(); i++) {
            node_value += strategy[i] * children_values[i];
        }

        vector<double> regret_delta(children.size());
        for (size_t i = 0; i < children.size(); i++) {
            regret_delta[i] = children_values[i] - node_value;
        }
        regret_data.accumulateRegretDelta(regret_delta);

        finalizeNode(node_value);
    }
}

void HollowMCCFR::PlayerMCCFR::processOpponentNode() {
    int my_idx = nodes_to_visit_stack_.size() - 1;
    auto& node_data = nodes_to_visit_stack_[my_idx];

    if (node_data.children_values.empty()) {
        auto action_node = static_pointer_cast<HollowActionNode>(node_data.node);
        SKey node_key = action_node->getStrategyKey();
        const vector<shared_ptr<HollowRoundNode>>& children = action_node->getChildren();

        auto [opp_regret_it, _] = cfr_regred_data_.regret_data_.try_emplace(
            node_key,
            children.size()  // constructor argument for RegretData
        );
        RegretData& regret_data = opp_regret_it->second;
        vector<double> strategy = regret_data.getRegretSumStrategy();

        int sampled_idx = sampleAction(strategy);
        node_data.children_probabilities = {strategy[sampled_idx]};

        nodes_to_visit_stack_.push_back({
            children[sampled_idx],
            node_data.active_player_reach_probability,
            {},
            {},
            my_idx,
            strategy[sampled_idx]
        });
    } else {
        finalizeNode(node_data.children_values[0]);
    }
}

void HollowMCCFR::PlayerMCCFR::finalizeNode(double value) {
    auto& node_data = nodes_to_visit_stack_.back();
    int parent_idx = node_data.parent_index;

    // consistency check
    if (parent_idx != NO_PARENT) {
        auto& parent = nodes_to_visit_stack_[parent_idx];
        size_t idx = parent.children_values.size();
        double p_as_child = parent.children_probabilities[idx];
        double p_as_parent = node_data.parent_child_transition_probability;
        if (p_as_child != p_as_parent) {
            throw logic_error("Transition probability is not consistent at index " + to_string(idx));
        }
    }

    nodes_to_visit_stack_.pop_back();

    if (parent_idx != NO_PARENT) {
        nodes_to_visit_stack_[parent_idx].children_values.push_back(value);
    }
}
