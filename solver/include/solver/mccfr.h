#pragma once

#include "solver/round_node.h"
#include "abstract/infoset/infoset.h"
#include "round_view/round_infoset.h"
#include <unordered_map>
#include <memory>
#include <vector>
#include <random>
#include <functional>

using namespace std;

// Monte Carlo CFR with External Sampling for Poker
// Samples opponent and chance actions, traverses all of the traverser's actions
class MCCFR {
public:
    // Storage for infoset data: both the regret/strategy data and the actual infoset object
    struct InfoSetData {
        InfoSet strategy_data;
        RoundInfoSet infoset_object;

        InfoSetData(int n_actions, const RoundInfoSet& infoset)
            : strategy_data(n_actions), infoset_object(infoset) {}
    };

    using InfoSetStorage = unordered_map<size_t, InfoSetData>;

    class Builder {
    public:
        Builder& setRootNode(shared_ptr<const PokerRoundNode> root_node);
        Builder& setSeed(uint64_t seed);
        Builder& setESoftRegsumStrategies(double e_soft);
        MCCFR build();

    private:
        shared_ptr<const PokerRoundNode> root_node_;
        uint64_t seed_ = random_device{}();
        double e_soft_regsum_strategies_ = 0.0;
    };

    MCCFR(
        shared_ptr<const PokerRoundNode> root_node,
        uint64_t seed = random_device{}(),
        double e_soft_regsum_strategies = 0.0
    );

    // Run one iteration of external sampling MCCFR
    // traverser: 0 or 1, the player whose strategy we're updating
    // Returns expected utility for the traverser
    double runIteration(int traverser);

    // Run multiple iterations, alternating traverser
    void runIterations(int n_iterations);

    // Get the stored infosets (strategy data)
    const InfoSetStorage& getInfoSetStorage() const;

    // Get strategy data only (for compatibility)
    unordered_map<size_t, InfoSet> getStrategyInfoSets() const;

    // Get infoset object by hash
    const RoundInfoSet* getInfoSetObject(size_t hash) const;

    // Get number of infosets
    size_t getNumInfoSets() const;

private:
    // External sampling: sample opponent/chance, traverse all of traverser's actions
    double externalSampling(
        shared_ptr<const PokerRoundNode> node,
        int traverser,
        double pi_opponent,  // probability of opponent reaching this node
        double pi_chance     // probability of chance reaching this node
    );

    double processDecisionNode(
        shared_ptr<const PokerRoundNode> node,
        int traverser,
        double pi_opponent,
        double pi_chance
    );

    double processChanceNode(
        shared_ptr<const PokerRoundNode> node,
        int traverser,
        double pi_opponent,
        double pi_chance
    );

    double processTerminalNode(
        shared_ptr<const PokerRoundNode> node,
        int traverser
    );

    // Get or create infoset data for a node
    InfoSetData& getOrCreateInfoSetData(shared_ptr<const PokerRoundNode> node);

    // Sample an action according to strategy
    int sampleAction(const vector<double>& strategy);

    // Sample uniformly from available actions
    int sampleUniform(int n_actions);

    shared_ptr<const PokerRoundNode> root_node_;
    InfoSetStorage infosets_;
    double e_soft_regsum_strategies_;

    mt19937_64 rng_;
    uniform_real_distribution<double> uniform_dist_{0.0, 1.0};
};

