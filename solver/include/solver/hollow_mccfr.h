#pragma once

#include "solver/cfr_data.h"
#include "solver/hollow_round_node.h"
#include "solver/infoset_data/cluster_cards_key.h"
#include "solver/infoset_data/hash_action_key.h"
#include "solver/infoset_data/infoset_key.h"
#include <cstdint>
#include <memory>
#include <random>
#include <variant>
#include <vector>

using namespace std;

enum class RNGType {
    SplitMix64,
    MinstdRand,
    MT19937,
    MT19937_64
};

namespace rng {

struct SplitMix64 {
    uint64_t state;
    explicit SplitMix64(uint64_t seed) : state(seed) {}
    double uniform01() {
        uint64_t z = (state += 0x9e3779b97f4a7c15ULL);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
        z ^= (z >> 31);
        return (z >> 11) * 0x1.0p-53;
    }
};

struct MinstdRand {
    std::minstd_rand gen;
    explicit MinstdRand(uint64_t seed) : gen(static_cast<uint32_t>(seed)) {}
    double uniform01() { return (gen() - 1) * (1.0 / 2147483646.0); }
};

struct MT19937 {
    std::mt19937 gen;
    explicit MT19937(uint64_t seed) : gen(static_cast<uint32_t>(seed)) {}
    double uniform01() { return gen() * (1.0 / 4294967296.0); }
};

struct MT19937_64 {
    std::mt19937_64 gen;
    explicit MT19937_64(uint64_t seed) : gen(seed) {}
    double uniform01() { return (gen() >> 11) * 0x1.0p-53; }
};

} // namespace rng

using RNGVariant = std::variant<
    rng::SplitMix64,
    rng::MinstdRand,
    rng::MT19937,
    rng::MT19937_64
>;

class HollowMCCFR {
public:
    using ISKey = InfoSetKey<ClusterCardsKey, HashActionKey>;

    HollowMCCFR(
        shared_ptr<HollowActionNode> root_node,
        int n_players,
        shared_ptr<CFRData<ISKey>> cfr_regred_data,
        RNGType rng_type = RNGType::SplitMix64
    );

    void run();

private:
    struct NodeData {
        shared_ptr<HollowRoundNode> node;
        double active_player_reach_probability;
        vector<double> children_values;
        vector<double> children_probabilities;
        int parent_index;
        double parent_child_transition_probability;
    };

    static constexpr int NO_PARENT = -1;

    class PlayerMCCFR {
    public:
        PlayerMCCFR(
            shared_ptr<HollowActionNode> root_node,
            int player_idx,
            CFRData<ISKey>& cfr_regred_data,
            RNGVariant& rng
        );
        void run();

    private:
        shared_ptr<HollowActionNode> root_node_;
        int player_idx_;
        CFRData<ISKey>& cfr_regred_data_;
        RNGVariant& rng_;
        vector<NodeData> nodes_to_visit_;

        void processNode();
        void processTerminalNode();
        void processPlayerNode();
        void processOpponentNode();
        void finalizeNode(double value);
        int sampleAction(const vector<double>& strategy);
    };

    shared_ptr<HollowActionNode> root_node_;
    shared_ptr<CFRData<ISKey>> cfr_regred_data_;
    RNGVariant rng_;
    int n_players_;

    static RNGVariant makeRNG(RNGType type);
};