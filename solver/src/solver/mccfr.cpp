#include "solver/mccfr.h"
#include <utils.h>
#include <stdexcept>
#include <algorithm>
#include <numeric>

// Builder implementation
MCCFR::Builder& MCCFR::Builder::setRootNode(shared_ptr<const PokerRoundNode> root_node) {
    root_node_ = root_node;
    return *this;
}

MCCFR::Builder& MCCFR::Builder::setSeed(uint64_t seed) {
    seed_ = seed;
    return *this;
}

MCCFR::Builder& MCCFR::Builder::setESoftRegsumStrategies(double e_soft) {
    e_soft_regsum_strategies_ = e_soft;
    return *this;
}

MCCFR MCCFR::Builder::build() {
    if (!root_node_) {
        throw invalid_argument("Root node cannot be null");
    }
    return MCCFR(root_node_, seed_, e_soft_regsum_strategies_);
}

// MCCFR implementation
MCCFR::MCCFR(
    shared_ptr<const PokerRoundNode> root_node,
    uint64_t seed,
    double e_soft_regsum_strategies
) :
    root_node_(root_node),
    e_soft_regsum_strategies_(e_soft_regsum_strategies),
    rng_(seed)
{
}

double MCCFR::runIteration(int traverser) {
    if (traverser != 0 && traverser != 1) {
        throw invalid_argument("Traverser must be 0 or 1");
    }
    return externalSampling(root_node_, traverser, 1.0, 1.0);
}

void MCCFR::runIterations(int n_iterations) {
    for (int i = 0; i < n_iterations; ++i) {
        // Alternate traverser each iteration
        int traverser = i % 2;
        runIteration(traverser);
    }
}

const MCCFR::InfoSetStorage& MCCFR::getInfoSetStorage() const {
    return infosets_;
}

unordered_map<size_t, InfoSet> MCCFR::getStrategyInfoSets() const {
    unordered_map<size_t, InfoSet> result;
    for (const auto& [hash, data] : infosets_) {
        result.emplace(hash, data.strategy_data);
    }
    return result;
}

const RoundInfoSet* MCCFR::getInfoSetObject(size_t hash) const {
    auto it = infosets_.find(hash);
    if (it == infosets_.end()) {
        return nullptr;
    }
    return &it->second.infoset_object;
}

size_t MCCFR::getNumInfoSets() const {
    return infosets_.size();
}

double MCCFR::externalSampling(
    shared_ptr<const PokerRoundNode> node,
    int traverser,
    double pi_opponent,
    double pi_chance
) {
    switch (node->getType()) {
        case GameNode::Type::Decision:
            return processDecisionNode(node, traverser, pi_opponent, pi_chance);
        case GameNode::Type::Chance:
            return processChanceNode(node, traverser, pi_opponent, pi_chance);
        case GameNode::Type::Terminal:
            return processTerminalNode(node, traverser);
        default:
            throw logic_error("Unexpected node type");
    }
}

double MCCFR::processDecisionNode(
    shared_ptr<const PokerRoundNode> node,
    int traverser,
    double pi_opponent,
    double pi_chance
) {
    const vector<int>& actions = node->getLegalActions();
    int n_actions = static_cast<int>(actions.size());
    int current_player = node->getCurrentPlayer();

    InfoSetData& infoset_data = getOrCreateInfoSetData(node);
    InfoSet& infoset = infoset_data.strategy_data;

    // Get current strategy (possibly epsilon-soft)
    vector<double> strategy = infoset.getRegretSumStrategy();
    if (e_soft_regsum_strategies_ > 0) {
        strategy = strategy_utils::epsilonSoftStrategy(e_soft_regsum_strategies_, strategy);
    }

    if (current_player == traverser) {
        // Traverser's node: explore all actions
        vector<double> action_utilities(n_actions, 0.0);

        for (int i = 0; i < n_actions; ++i) {
            auto next_node = node->applyActionTyped(actions[i]);
            action_utilities[i] = externalSampling(
                next_node, traverser, pi_opponent, pi_chance
            );
        }

        // Compute expected utility under current strategy
        double node_utility = 0.0;
        for (int i = 0; i < n_actions; ++i) {
            node_utility += strategy[i] * action_utilities[i];
        }

        // Compute and accumulate regrets
        // Weight by opponent reach probability and chance probability
        double regret_weight = pi_opponent * pi_chance;
        for (int i = 0; i < n_actions; ++i) {
            double regret = action_utilities[i] - node_utility;
            infoset.setInstantRegret(i, regret);
        }
        infoset.accumulateRegret(regret_weight);

        // Accumulate strategy (weighted by how often we reach this infoset)
        // In external sampling, we always reach our own infosets with probability 1
        infoset.accumulateStrategy(1.0);

        return node_utility;

    } else {
        // Opponent's node: sample a single action according to their strategy
        int sampled_idx = sampleAction(strategy);
        auto next_node = node->applyActionTyped(actions[sampled_idx]);

        // Update opponent reach probability
        double new_pi_opponent = pi_opponent * strategy[sampled_idx];

        return externalSampling(next_node, traverser, new_pi_opponent, pi_chance);
    }
}

double MCCFR::processChanceNode(
    shared_ptr<const PokerRoundNode> node,
    int traverser,
    double pi_opponent,
    double pi_chance
) {
    const vector<int>& actions = node->getLegalActions();
    const vector<double>& probs = node->getChanceProbabilities();
    int n_actions = static_cast<int>(actions.size());

    // Sample a single chance outcome
    int sampled_idx = sampleAction(probs);
    auto next_node = node->applyActionTyped(actions[sampled_idx]);

    // Update chance reach probability
    double new_pi_chance = pi_chance * probs[sampled_idx];

    return externalSampling(next_node, traverser, pi_opponent, new_pi_chance);
}

double MCCFR::processTerminalNode(
    shared_ptr<const PokerRoundNode> node,
    int traverser
) {
    const vector<double>& utilities = node->getTerminalUtilities();
    return utilities[traverser];
}

MCCFR::InfoSetData& MCCFR::getOrCreateInfoSetData(shared_ptr<const PokerRoundNode> node) {
    size_t hash = node->getInfoSetKeyInt();

    auto it = infosets_.find(hash);
    if (it != infosets_.end()) {
        return it->second;
    }

    // Create new infoset data
    RoundInfoSet infoset_obj = node->getCurrentPlayerInfoSet();
    int n_actions = static_cast<int>(node->getLegalActions().size());

    auto [inserted_it, success] = infosets_.emplace(
        std::piecewise_construct,
        std::forward_as_tuple(hash),
        std::forward_as_tuple(n_actions, infoset_obj)
    );

    return inserted_it->second;
}

int MCCFR::sampleAction(const vector<double>& strategy) {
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

int MCCFR::sampleUniform(int n_actions) {
    uniform_int_distribution<int> dist(0, n_actions - 1);
    return dist(rng_);
}

