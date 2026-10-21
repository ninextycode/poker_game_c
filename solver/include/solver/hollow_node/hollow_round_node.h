#pragma once

#include <span>
#include <vector>
#include <memory>
#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include "hand_data/pot.h"
#include "solver/shared_data/cards_key_store.h"
#include "solver/straregy_key/action_history_key.h"
#include "solver/straregy_key/action_key_registry.h"
#include "solver/straregy_key/strategy_key.h"
#include "solver/shared_data/player_equity_store.h"
#include "solver/serialization/game_header.h"
#include "solver/round_cards/cards_data_interface.h"

// nodes to build a tree where all chance nodes are collapsed
// and only one chance action is picked
// the pick itself must be done outside of the tree
// the nodes just give the skeleton 

using namespace std;

struct DeserializeData;

class HollowRoundNode {
public:
    virtual ~HollowRoundNode() = default;

    virtual bool isTerminal() const { return false; }
    virtual bool isShowdown() const { return false; }

    virtual vector<byte> serialize() const = 0;

    virtual uint8_t getTypeTag() const = 0;

    uint64_t getMemoryAddressId() const {
        return reinterpret_cast<uint64_t>(this);
    }

    /** Full subtree equality (type tag, then type-specific data and children). */
    static bool hollowNodeEqual(const HollowRoundNode& a, const HollowRoundNode& b);

    static DeserializeData deserialize(
        const vector<byte>& buf,
        shared_ptr<ClusterCardsKeyStore> cards_key_store,
        shared_ptr<PlayerEquityStore> player_equity_store
    );
};


struct DeserializeData {
    uint64_t original_id_;
    shared_ptr<HollowRoundNode> node_;
    vector<int> children_actions_;
    vector<uint64_t> children_ids_;

    static void mergeChildren(
        unordered_map<uint64_t, DeserializeData>& nodes
    );
};

struct GameTreeData {
    GameHeader game_header;
    shared_ptr<HollowRoundNode> root;
};


void validateHollowTree(const HollowRoundNode& root);


class HollowActionNode : public HollowRoundNode {
public:
    static constexpr uint8_t TYPE_TAG = 0;

    using SKey = StrategyKey<CardsClusterKey, ActionHistoryKey>;
    using CKeyStore = ClusterCardsKeyStore;

    HollowActionNode(
        Stage current_stage,
        int current_player_idx,
        const RoundActions& action_history,
        shared_ptr<CKeyStore> cards_key_store,

        const vector<int>& children_actions = {},
        const vector<shared_ptr<HollowRoundNode>>& children = {}
    );

    void setChildren(
        const vector<int>& children_actions,
        const vector<shared_ptr<HollowRoundNode>>& children
    );

    void addChild(int action, shared_ptr<HollowRoundNode> child);

    // function that depends on the cards_key_store_
    SKey getStrategyKey() const;

    const ActionHistoryKey& getActionKey() const;
    uint32_t getActionKeyId() const { return action_key_id_; }
    void setActionKeyId(uint32_t action_key_id) { action_key_id_ = action_key_id; }
    // trivial getters are inline: they run several times per node visit in MCCFR traversal
    const vector<shared_ptr<HollowRoundNode>>& getChildren() const { return children_; }
    const vector<int>& getChildrenActions() const { return children_actions_; }
    size_t getNChildren() const { return children_.size(); }

    shared_ptr<HollowRoundNode> getChildByAction(int action) const;
    shared_ptr<HollowRoundNode> getChildByIndex(size_t idx) const;
    int getCurrentPlayer() const { return current_player_idx_; }
    bool isTerminal() const override { return false; }
    Stage getCurrentStage() const { return current_stage_; }

    uint8_t getTypeTag() const override { return TYPE_TAG; }

    /** Subtree equality including `cards_key_store_` shared_ptr identity (`operator==` on shared_ptr). */
    bool operator==(const HollowActionNode& other) const;

    vector<byte> serialize() const override;

    static DeserializeData deserialize(
        const vector<byte>& bytes,
        shared_ptr<CKeyStore> cards_key_store
    );
private:
    Stage current_stage_;
    int current_player_idx_;

    ActionHistoryKey action_key_;
    uint32_t action_key_id_ = ActionKeyRegistry::INVALID_ID;
    shared_ptr<ClusterCardsKeyStore> cards_key_store_;

    vector<int> children_actions_;
    vector<shared_ptr<HollowRoundNode>> children_;
};


class HollowTerminalNode : public HollowRoundNode {
public:
    ~HollowTerminalNode() override = default;
    bool isTerminal() const override final { return true; }
    virtual vector<double> getRoundEV() const = 0;
};


class HollowTerminalNodeShowdown : public HollowTerminalNode {
public:
    static constexpr uint8_t TYPE_TAG = 1;
    
    bool isShowdown() const override { return true; }

    HollowTerminalNodeShowdown(
        Stage stage,
        const vector<Pot<double>>& contested_pots_bb,
        const vector<double>& player_bets_bb,
        shared_ptr<PlayerEquityStore> player_equity_store
    );

    vector<double> getRoundEV() const override;
    vector<double> getRoundEV(
        const IPlayerEquityLookup& equity_lookup
    ) const;

    double getPlayerEV(
        int player_idx,
        const IPlayerEquityLookup& equity_lookup
    ) const;

    uint8_t getTypeTag() const override { return TYPE_TAG; }

    vector<byte> serialize() const override;
    static DeserializeData deserialize(
        const vector<byte>& bytes,
        shared_ptr<PlayerEquityStore> player_equity_store
    );

    Stage getCurrentStage() const { return stage_; }
    /** Includes `player_equity_store_` shared_ptr identity (`operator==` on shared_ptr). */
    bool operator==(const HollowTerminalNodeShowdown& other) const;
private:
    Stage stage_;
    vector<Pot<double>> contested_pots_bb_;
    vector<double> player_bets_negative_;

    shared_ptr<PlayerEquityStore> player_equity_store_;
};


class HollowTerminalNodeFold : public HollowTerminalNode {
public:
    static constexpr uint8_t TYPE_TAG = 2;

    HollowTerminalNodeFold(
        const vector<Pot<double>>& contested_pots_bb,
        int winner_idx,
        const vector<double>& player_bets_bb
    );

    vector<double> getRoundEV() const override;
    double getPlayerEV(int player_idx) const { return equity_[player_idx]; }

    uint8_t getTypeTag() const override { return TYPE_TAG; }

    vector<byte> serialize() const override;
    static DeserializeData deserialize(const vector<byte>& bytes);

    bool operator==(const HollowTerminalNodeFold& other) const;

    HollowTerminalNodeFold(vector<double> payoff_bb);
private:
    vector<double> equity_;
};
