#include <array>
#include <cassert>
#include <memory>
#include <optional>
#include <span>
#include <vector>
#include "hand_data/stage.h"
#include "solver/round_cards/joint_hand_range.h"
#include "solver/mccfr/hollow_mccfr.h"
#include "solver/round_cards/cards_data_interface.h"
#include "solver/round_cards/card_sampler.h"

using namespace std;


struct MCCFRUpdate {
    vector<double> regret_delta;
    vector<double> cumulative_strategy_delta;

    explicit MCCFRUpdate(size_t n_actions)
        : regret_delta(n_actions, 0.0),
          cumulative_strategy_delta(n_actions, 0.0) {}
};

class ParallelHollowMCCFRWorker;

class ParallelHollowMCCFR {
public:
    using SKey = StrategyKey<CardsClusterKey, ActionHashKey>;
    using UpdateData = gtl::flat_hash_map<SKey, MCCFRUpdate>;

    ParallelHollowMCCFR(
        shared_ptr<HollowActionNode> root_node,
        shared_ptr<CFRData<SKey>> cfr_data,
        const vector<optional<HandRange>>& ranges,
        vector<uint8_t> fixed_community_cards,
        shared_ptr<ICardsClusterKeyMap> cluster_cards_keys_map,
        shared_ptr<IEquityMap> equity_map
    );

    void run(size_t n_preflop_samples, bool parallel = true);

private:
    void accumulateUpdateData(const shared_ptr<UpdateData>& update_data);

    rng::SplitMix64 seed_maker_;

    shared_ptr<HollowActionNode> root_node_;
    shared_ptr<CFRData<SKey>> cfr_data_;
    size_t n_players_;
    JointHandRange::HandRangeData preflop_hands_;
    vector<uint8_t> fixed_community_cards_;
    shared_ptr<ICardsClusterKeyMap> cluster_cards_keys_map_;
    shared_ptr<IEquityMap> equity_map_;
    vector<ParallelHollowMCCFRWorker> workers_;

    size_t global_training_index_ = 0;
};


class ParallelHollowMCCFRWorker {
public:
    using SKey = ParallelHollowMCCFR::SKey;
    using UpdateData = ParallelHollowMCCFR::UpdateData;

    ParallelHollowMCCFRWorker(
        const shared_ptr<HollowActionNode>& root_node,
        shared_ptr<const CFRData<SKey>> cfr_data,
        const shared_ptr<ICardsClusterKeyMap>& cluster_cards_keys_map,
        const shared_ptr<IEquityMap>& equity_map,
        uint64_t action_rng_seed,
        uint64_t card_sampler_seed
    );

    void runSample(
        const vector<Hand>& sampled_alive_hands,
        const vector<int>& alive_player_idxs,
        size_t n_players,
        const vector<uint8_t>& fixed_community_cards
    );

    shared_ptr<UpdateData> extractUpdateData();

private:
    struct TraversalFrame {
        enum class Phase : uint8_t {
            Initialize,
            TraverseChildren,
            Finalize
        };

        const HollowRoundNode* node = nullptr;
        Phase phase = Phase::Initialize;
        double active_player_reach_probability = 1.0;
        size_t sampled_child_idx = 0;

        optional<SKey> strategy_key;
        vector<double> strategy;
        vector<double> child_values;
        double node_value = 0.0;

        // Unchecked downcasts. The traversal flow guarantees the node kind; the
        // asserts catch a mis-routed frame in debug and compile out in release.
        const HollowActionNode* castActionNode() const {
            assert(node && !node->isTerminal());
            return static_cast<const HollowActionNode*>(node);
        }
        const HollowTerminalNodePotEquity* castShowdownNode() const {
            assert(node && node->isShowdown());
            return static_cast<const HollowTerminalNodePotEquity*>(node);
        }
        const HollowTerminalNodeFold* castFoldNode() const {
            assert(node && node->isTerminal() && !node->isShowdown());
            return static_cast<const HollowTerminalNodeFold*>(node);
        }
        void resetForNode(
            const HollowRoundNode* next_node, double reach_probability
        ) {
            node = next_node;
            phase = Phase::Initialize;
            active_player_reach_probability = reach_probability;
            sampled_child_idx = 0;
            strategy_key.reset();
            strategy.clear();
            child_values.clear();
            node_value = 0.0;
        }
    };

    // use references to the parent object (it outlives every run)
    const shared_ptr<HollowActionNode>& root_node_;
    const shared_ptr<ICardsClusterKeyMap>& cluster_cards_keys_map_;
    const shared_ptr<IEquityMap>& equity_map_;

    // copied to keep the const-on-pointee guarantee:
    // a worker must not mutate the shared regret data
    shared_ptr<const CFRData<SKey>> cfr_data_;

    rng::SplitMix64 action_rng_;
    SimpleCardSampler card_sampler_;
    vector<TraversalFrame> stack_frames_;
    size_t stack_depth_ = 0;
    shared_ptr<UpdateData> update_data_;
    int active_player_idx_ = 0;
    vector<Hand> seat_hands_;
    array<uint8_t, 5> community_cards_{};
    Stage first_cards_key_stage_ = Stage::PREFLOP;
    Stage last_cards_key_stage_ = Stage::RIVER;
    // Indexed by player; inactive seats remain empty (default-initialized)
    vector<ICardsClusterKeyMap::KeysByStages> cards_keys_by_player_;

    TraversalFrame& getStackTopFrame();
    void pushStackFrame(
        const HollowRoundNode* node, double reach_probability
    );
    void popStackFrame();

    void resetWorker(
        const vector<Hand>& sampled_alive_hands,
        const vector<int>& alive_player_idxs,
        size_t n_players,
        const vector<uint8_t>& fixed_community_cards
    );
    void runCfrTraversal(int player_idx);

    span<const uint8_t> getCommunityCards(Stage stage) const;
    const CardsClusterKey& cardsKeyForPlayerStage(int player, Stage stage) const;

    void initializeFrame(TraversalFrame& frame);
    void processNextChild(TraversalFrame& frame);
    void finalizeFrame(TraversalFrame& frame);
    void popFrameAndPropagateValue();

    double getActivePlayerTerminalValue(const TraversalFrame& frame) const;

    void initializeActivePlayerFrame(TraversalFrame& frame);
    void initializeOpponentFrame(TraversalFrame& frame);
    void initializeKeyAndStrategy(TraversalFrame& frame);

    void finalizeActivePlayerFrame(TraversalFrame& frame);
    void finalizeOpponentFrame(TraversalFrame& frame);

    void pushActivePlayerChildFrame(TraversalFrame& frame, size_t child_idx);
    void pushSampledOpponentChildFrame(TraversalFrame& frame);

    size_t sampleAction(const vector<double>& strategy);
};
