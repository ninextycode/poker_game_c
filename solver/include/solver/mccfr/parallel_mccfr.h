#pragma once

#include <array>
#include <cassert>
#include <memory>
#include <optional>
#include <span>
#include <vector>
#include "gtl/phmap.hpp"
#include "hand_data/stage.h"
#include "solver/misc_utils/live_players_idx.h"
#include "solver/round_cards/joint_hand_range.h"
#include "solver/straregy_key/hash_utils.h"
#include "solver/mccfr/bucketed_cfr_data.h"
#include "solver/mccfr/hollow_mccfr.h"
#include "solver/round_cards/cards_data_interface.h"
#include "solver/round_cards/card_sampler.h"
#include "solver/mccfr/hollow_mccfr_define.h"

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
    // ActionID and CardsClusterKey together form the same information unit as the single StrategyKey
    ActionId action_id = ActionKeyRegistry::INVALID_ID;
    CardsClusterKey cards_key;

    StrategyDelta update;

    UpdateRecord(ActionId action_id_in, CardsClusterKey cards_key_in, StrategyDelta update_in) :
        action_id(action_id_in),
        cards_key(std::move(cards_key_in)),
        update(std::move(update_in))
    {}

    UpdateRecord(ActionId action_id_in, CardsClusterKey cards_key_in, size_t n_actions) :
        action_id(action_id_in),
        cards_key(std::move(cards_key_in)),
        update(n_actions)
    {}
};

class ParallelHollowMCCFRWorker;

class ParallelHollowMCCFR {
public:
    ParallelHollowMCCFR(
        shared_ptr<HollowActionNode> root_node,
        shared_ptr<BucketedCFRData> cfr_data,
        const vector<optional<HandRange>>& ranges,
        vector<uint8_t> fixed_community_cards,
        shared_ptr<ICardsClusterKeyMap> cluster_cards_keys_map,
        shared_ptr<IEquityMap> equity_map
    );

    void run(size_t n_preflop_samples, bool parallel = true);


    struct Stats {
        size_t records_accumulated = 0;
        size_t strategy_entries_created = 0;
        size_t strategy_entries_updated = 0;
        double traversal_compute_time_s = 0.0;
        double updates_accumulation_time_s = 0.0;
    };

    const Stats& stats() const { return stats_; }
private:
    void accumulateUpdateRecords(span<const UpdateRecord> records);

    rng::SplitMix64 seed_maker_;

    shared_ptr<HollowActionNode> root_node_;
    shared_ptr<BucketedCFRData> cfr_data_;
    LivePlayersIdx alive_players_idx_;
    JointHandRange::HandRangeData preflop_hands_;
    vector<uint8_t> fixed_community_cards_;
    shared_ptr<ICardsClusterKeyMap> cluster_cards_keys_map_;
    shared_ptr<IEquityMap> equity_map_;
    vector<ParallelHollowMCCFRWorker> workers_;

    size_t global_training_index_ = 0;
    Stats stats_;
};


class ParallelHollowMCCFRWorker {
public:
    ParallelHollowMCCFRWorker(
        const shared_ptr<HollowActionNode>& root_node,
        shared_ptr<const BucketedCFRData> cfr_data,
        const shared_ptr<ICardsClusterKeyMap>& cluster_cards_keys_map,
        const shared_ptr<IEquityMap>& equity_map,
        uint64_t action_rng_seed,
        uint64_t card_sampler_seed
    );

    void runForOneCardsSample(
        const vector<Hand>& sampled_alive_hands,
        const LivePlayersIdx& alive_players_idx,
        const vector<uint8_t>& fixed_community_cards
    );

    span<const UpdateRecord> getUpdateRecords() const {
        return span<const UpdateRecord>(
            update_records_.data(), n_update_records_
        );
    }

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

        ActionId action_id = ActionKeyRegistry::INVALID_ID;
        // we build a catalog of all possible CardsClusterKeys for each player stage
        // the frame's pointer is to point to the cards_keys_by_player_ calalog entry
        const CardsClusterKey* cards_key = nullptr;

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
            action_id = ActionKeyRegistry::INVALID_ID;
            cards_key = nullptr;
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
    shared_ptr<const BucketedCFRData> cfr_data_;

    rng::SplitMix64 action_rng_;
    SimpleCardSampler card_sampler_;
    vector<TraversalFrame> stack_frames_;
    size_t stack_depth_ = 0;
    // Use flat data vector for update data,
    // each entry is unique and doesnt need to be merged at the level of worker
    // Each key for the node traversed by worker
    // has unique data of player actions up to the node
    // Each update generated by worker is a unique entry with a unique key
    // This is dependent on the use of ActionHistoryKey class
    vector<UpdateRecord> update_records_;
    size_t n_update_records_ = 0;

    #ifndef NDEBUG
    struct DealUpdateKey {
        ActionId action_id;
        CardsClusterKey cards_key;

        bool operator==(const DealUpdateKey& other) const {
            return action_id == other.action_id && cards_key == other.cards_key;
        }
    };
    struct DealUpdateKeyHash {
        size_t operator()(const DealUpdateKey& key) const {
            return HashUtils::hashCombine(
                size_t(key.action_id), key.cards_key.getHash()
            );
        }
    };
    gtl::flat_hash_set<DealUpdateKey, DealUpdateKeyHash> deal_keys_debug_;
    #endif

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
        const LivePlayersIdx& alive_players_idx,
        const vector<uint8_t>& fixed_community_cards
    );
    void runCfrTraversal(int player_idx);
    UpdateRecord& getNextUpdateRecordEntry(
        ActionId action_id, CardsClusterKey cards_key, size_t n_actions
    );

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

}  // namespace hollow_mccfr
