#if 0 // disable file

#include "solver/mccfr.h"
#include <utils.h>
#include <stdexcept>
#include <algorithm>
#include <numeric>
#include <cassert>

// Builder implementation
ExternalSamplingCFR::Builder& ExternalSamplingCFR::Builder::setRootNode(shared_ptr<const RoundNode> root_node) {
    root_node_ = root_node;
    return *this;
}

ExternalSamplingCFR::Builder& ExternalSamplingCFR::Builder::setSeed(uint64_t seed) {
    seed_ = seed;
    return *this;
}

ExternalSamplingCFR::Builder& ExternalSamplingCFR::Builder::setESoftRegsumStrategies(double e_soft) {
    e_soft_regsum_strategies_ = e_soft;
    return *this;
}

ExternalSamplingCFR ExternalSamplingCFR::Builder::build() {
    if (!root_node_) {
        throw invalid_argument("Root node cannot be null");
    }
    return ExternalSamplingCFR(root_node_, seed_, e_soft_regsum_strategies_);
}

// ExternalSamplingCFR implementation
ExternalSamplingCFR::ExternalSamplingCFR(
    shared_ptr<const RoundNode> root_node,
    uint64_t seed,
    double e_soft_regsum_strategies
) :
    root_node_(root_node),
    e_soft_regsum_strategies_(e_soft_regsum_strategies),
    rng_(seed)
{
}

double ExternalSamplingCFR::runIteration(int current_player) {
    if (current_player < 0 || current_player >= root_node_->getNumPlayers()) {
        throw invalid_argument("current_player must be within range of number of players");
    }
    return processNode(root_node_, current_player, 1.0, 1.0, 1.0);
}

void ExternalSamplingCFR::runIterations(int n_iterations) {
    int n_players = root_node_->getNumPlayers();
    for (int i = 0; i < n_iterations; ++i) {
        // Alternate current_player each iteration
        int current_player = i % n_players;
        runIteration(current_player);
    }
}

const RegretDataMap<size_t>& ExternalSamplingCFR::getRegretDataMap() const {
    return regret_data_;
}

RegretDataMap<size_t>& ExternalSamplingCFR::getRegretDataMap() {
    return regret_data_;
}

const ExternalSamplingCFR::InfoSetMetaMap& ExternalSamplingCFR::getInfoSetMetaMap() const {
    return infoset_meta_;
}

const RoundInfoSet& ExternalSamplingCFR::getInfoSetObject(size_t hash) const {
    auto it = infoset_meta_.find(hash);
    if (it == infoset_meta_.end()) {
        throw invalid_argument("InfoSet not found");
    }
    return it->second.info_set;
}

const vector<int>& ExternalSamplingCFR::getAvailableActions(size_t hash) const {
    auto it = infoset_meta_.find(hash);
    if (it == infoset_meta_.end()) {
        throw invalid_argument("InfoSet not found");
    }
    return it->second.available_actions;
}

const RegretData& ExternalSamplingCFR::getRegretData(size_t hash) const {
    auto it = regret_data_.find(hash);
    if (it == regret_data_.end()) {
        throw invalid_argument("RegretData not found");
    }
    return it->second;
}

size_t ExternalSamplingCFR::getVisitCount(size_t hash) const {
    auto it = infoset_meta_.find(hash);
    if (it == infoset_meta_.end()) {
        throw invalid_argument("InfoSet not found");
    }
    return it->second.visit_count;
}

size_t ExternalSamplingCFR::getNumInfoSets() const {
    return regret_data_.size();
}

double ExternalSamplingCFR::processNode(
    shared_ptr<const RoundNode> node,
    int current_player,
    double pi_current_player,
    double pi_opponents,
    double pi_chance
) {
    switch (node->getType()) {
        case GameNode::Type::Decision:
            return processDecisionNode(node, current_player, pi_current_player, pi_opponents, pi_chance);
        case GameNode::Type::Chance:
            return processChanceNode(node, current_player, pi_current_player, pi_opponents, pi_chance);
        case GameNode::Type::Terminal:
            return processTerminalNode(node, current_player);
        default:
            throw logic_error("Unexpected node type");
    }
}

double ExternalSamplingCFR::processDecisionNode(
    shared_ptr<const RoundNode> node,
    int current_player,
    double pi_current_player,
    double pi_opponents,
    double pi_chance
) {
    if (node->getCurrentPlayer() == current_player) {
        return processCurrentPlayerNode(node, current_player, pi_current_player, pi_opponents, pi_chance);
    } else {
        return processOpponentPlayerNode(node, current_player, pi_current_player, pi_opponents, pi_chance);
    }
}

double ExternalSamplingCFR::processCurrentPlayerNode(
    shared_ptr<const RoundNode> node,
    int current_player,
    double pi_current_player,
    double pi_opponents,
    double pi_chance
) {
    const vector<int>& actions = node->getLegalActions();
    int n_actions = actions.size();

    auto [regret_data, infoset_meta] = getOrCreateInfoSetData(node);
    infoset_meta.visit_count++;

    vector<double> strategy = regret_data.getRegretSumStrategy();
    if (e_soft_regsum_strategies_ > 0) {
        strategy = strategy_utils::epsilonSoftStrategy(
            e_soft_regsum_strategies_, strategy
        );
    }

    vector<double> action_utilities(n_actions, 0.0);
    for (int i = 0; i < n_actions; ++i) {
        auto next_node = node->applyActionTyped(actions[i]);

        double new_pi_current = pi_current_player * strategy[i];

        action_utilities[i] = processNode(
            next_node, current_player, new_pi_current, pi_opponents, pi_chance
        );
    }

    // Compute expected utility under current strategy
    double node_utility = 0.0;
    for (int i = 0; i < n_actions; ++i) {
        node_utility += strategy[i] * action_utilities[i];
    }

    // Compute and accumulate regrets
    // Do not weight
    // standard weight of pi_opponents * pi_chance cancels out under external sampling
    for (int i = 0; i < n_actions; ++i) {
        double regret = action_utilities[i] - node_utility;
        regret_data.setInstantRegret(i, regret);
    }
    regret_data.accumulateRegret(1.0);

    // Accumulate strategy (weighted by how often we reach this infoset)
    // We weight by player reach probability to this infoset
    double strategy_weight = pi_current_player;
    regret_data.accumulateStrategy(strategy_weight);

    return node_utility;
}

double ExternalSamplingCFR::processOpponentPlayerNode(
    shared_ptr<const RoundNode> node,
    int current_player,
    double pi_current_player,
    double pi_opponents,
    double pi_chance
) {
    const vector<int>& actions = node->getLegalActions();

    auto [regret_data, infoset_meta] = getOrCreateInfoSetData(node);
    infoset_meta.visit_count++;

    // Get current strategy (possibly epsilon-soft)
    vector<double> strategy = regret_data.getRegretSumStrategy();

    if (e_soft_regsum_strategies_ > 0) {
        strategy = strategy_utils::epsilonSoftStrategy(e_soft_regsum_strategies_, strategy);
    }

    // Opponent's node: sample a single action according to their strategy
    int sampled_idx = sampleAction(strategy);
    auto next_node = node->applyActionTyped(actions[sampled_idx]);

    // Update opponent reach probability
    double new_pi_opponents = pi_opponents * strategy[sampled_idx];

    return processNode(next_node, current_player, pi_current_player, new_pi_opponents, pi_chance);
}

double ExternalSamplingCFR::processChanceNode(
    shared_ptr<const RoundNode> node,
    int current_player,
    double pi_current_player,
    double pi_opponents,
    double pi_chance
) {
    const vector<int>& actions = node->getLegalActions();
    const vector<double>& probs = node->getChanceProbabilities();

    // Sample a single chance outcome
    int sampled_idx = sampleAction(probs);
    auto next_node = node->applyActionTyped(actions[sampled_idx]);

    // Update chance reach probability
    double new_pi_chance = pi_chance * probs[sampled_idx];

    return processNode(next_node, current_player, pi_current_player, pi_opponents, new_pi_chance);
}

double ExternalSamplingCFR::processTerminalNode(
    shared_ptr<const RoundNode> node,
    int current_player
) {
    const vector<double>& utilities = node->getTerminalUtilities();
    return utilities[current_player];
}


pair<RegretData&, ExternalSamplingCFR::InfoSetMeta&> ExternalSamplingCFR::getOrCreateInfoSetData(
    shared_ptr<const RoundNode> node
) {
    size_t hash = node->getInfoSetKeyInt();
    const vector<int>& actions = node->getLegalActions();

    // Try to insert into regret_data_ map
    auto [regret_it, regret_inserted] = regret_data_.try_emplace(
        hash,
        static_cast<int>(actions.size())
    );

    // Verify action count consistency for existing entries
    if (!regret_inserted) {
        assert(regret_it->second.getRegretSum().size() == actions.size() &&
               "Action count mismatch for infoset hash - possible hash collision or bug");
    }

    // Try to insert into infoset_meta_ map
    auto [meta_it, meta_inserted] = infoset_meta_.try_emplace(
        hash,
        node->getCurrentPlayerInfoSet(),
        actions
    );

    return {regret_it->second, meta_it->second};
}

int ExternalSamplingCFR::sampleAction(const vector<double>& strategy) {
    double r = uniform_dist_(rng_);
    double cumulative = 0.0;

    for (size_t i = 0; i < strategy.size(); ++i) {
        cumulative += strategy[i];
        if (r < cumulative) {
            return static_cast<int>(i);
        }
    }

    // Fallback to last action (handles floating point edge cases)
    return static_cast<int>(strategy.size() - 1);
}

int ExternalSamplingCFR::sampleUniform(int n_actions) {
    uniform_int_distribution<int> dist(0, n_actions - 1);
    return dist(rng_);
}

#endif // disable file