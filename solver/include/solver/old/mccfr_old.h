#if 0 // disable file

#pragma once

#include "solver/game_node/round_node.h"
#include "abstract/regret_data/regret_data.h"
#include "abstract/regret_data/regret_data_map.h"
#include "round_view/round_infoset.h"
#include <cstddef>
#include <unordered_map>
#include <memory>
#include <vector>
#include <random>
#include "solver/crf_data.h"

using namespace std;



class InfoSetIdRep : public InfoSetRepresentor {
public:
    size_t operator() (const IRoundInfoSet& is) noexcept override { return RoundInfoSetHash::getHash(is) };
    string toString(const  IRoundInfoSet& is) override { return is.toJsonString(); }
};


// Monte Carlo CFR with External Sampling for Poker
// Samples opponent and chance actions, traverses all of the traverser's actions
class ExternalSamplingCFR {
public:
    using InfoSetMetaMap = unordered_map<size_t, InfoSetMeta>;

    class Builder {
    public:
        Builder& setRootNode(shared_ptr<const PokerRoundNode> root_node);
        Builder& setSeed(uint64_t seed);
        Builder& setESoftRegsumStrategies(double e_soft);
        Builder& setInfoSetRepresentor(InfoSetRepresentor& rep);
        ExternalSamplingCFR build();

    private:
        shared_ptr<const PokerRoundNode> root_node_;
        uint64_t seed_ = random_device{}();
        double e_soft_regsum_strategies_ = 0.0;
    };

    ExternalSamplingCFR(
        shared_ptr<const PokerRoundNode> root_node,
        uint64_t seed = random_device{}(),
        double e_soft_regsum_strategies = 0.0
    );

    // Run one iteration of external sampling ExternalSamplingCFR
    // main_player_idx: the player whose strategy we're updating
    // Returns expected utility for the main player
    double runIteration(int main_player_idx);

    // Run multiple iterations, alternating main player
    void runIterations(int n_iterations);

    // Get the regret data map (compatible with regret_data_utils)
    const RegretDataMap<size_t>& getRegretDataMap() const;
    RegretDataMap<size_t>& getRegretDataMap();

    // Get the infoset metadata map
    const InfoSetMetaMap& getInfoSetMetaMap() const;

    // Get infoset object by hash
    const RoundInfoSet& getInfoSetObject(size_t hash) const;

    // Get available actions by hash
    const vector<int>& getAvailableActions(size_t hash) const;

    // Get regret data by hash
    const RegretData& getRegretData(size_t hash) const;

    // Get visit count by hash
    size_t getVisitCount(size_t hash) const;

    // Get number of infosets
    size_t getNumInfoSets() const;

private:
    // External sampling: sample opponent/chance, traverse all of traverser's actions
    double processNode(
        shared_ptr<const PokerRoundNode> node,
        int current_player,
        double pi_current_player,  // probability of current player reaching this node
        double pi_opponents,  // probability of opponent reaching this node
        double pi_chance     // probability of chance reaching this node
    );

    double processDecisionNode(
        shared_ptr<const PokerRoundNode> node,
        int current_player,
        double pi_current_player,
        double pi_opponents,
        double pi_chance
    );

    double processCurrentPlayerNode(
        shared_ptr<const PokerRoundNode> node,
        int current_player,
        double pi_current_player,
        double pi_opponents,
        double pi_chance
    );

    double processOpponentPlayerNode(
        shared_ptr<const PokerRoundNode> node,
        int current_player,
        double pi_current_player,
        double pi_opponents,
        double pi_chance
    );

    double processChanceNode(
        shared_ptr<const PokerRoundNode> node,
        int current_player,
        double pi_current_player,
        double pi_opponents,
        double pi_chance
    );

    double processTerminalNode(
        shared_ptr<const PokerRoundNode> node,
        int current_player
    );

    // Get or create regret data and metadata for a node
    // Returns pair of references: (RegretData&, InfoSetMeta&)
    pair<RegretData&, InfoSetMeta&> getOrCreateInfoSetData(shared_ptr<const PokerRoundNode> node);

    // Sample an action according to strategy
    int sampleAction(const vector<double>& strategy);

    // Sample uniformly from available actions
    int sampleUniform(int n_actions);

    shared_ptr<const PokerRoundNode> root_node_;
    RegretDataMap<size_t> regret_data_;
    InfoSetMetaMap infoset_meta_;
    double e_soft_regsum_strategies_;

    mt19937_64 rng_;
    uniform_real_distribution<double> uniform_dist_{0.0, 1.0};
};

#endif // disable file