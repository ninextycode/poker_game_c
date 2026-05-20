#pragma once

#include "hand_data/pot.h"
#include "solver/misc_utils/live_players_idx.h"
#include "solver/mixed_cards_node/mc_range_cards_data.h"
#include "solver/mixed_cards_node/mc_live_cards_helper.h"
#include <cstddef>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>
#include "round_view/action_history.h"
#include "solver/round_cards/joint_hand_range.h"

using namespace std;


namespace mixed_cards {

struct MixedCardsDeserializeData;

/*
Nodes here represent the approach where the hands are sampled
The preflop ranges, the preflop actions and a particular preflop are fixed
The turn and river are considered through the full enumeration of the possible cards
*/

class MixedCardsRoundNode {
public:
    MixedCardsRoundNode() = default;
    virtual ~MixedCardsRoundNode() = default;

    virtual bool isTerminal() const { return false; }
    virtual bool isShowdown() const { return false; }
    virtual bool isDecision() const { return false; }
    virtual bool isChance() const { return false; }
    virtual bool hasChildren() const { return false; }
    
    virtual vector<byte> serialize() const = 0;
    virtual uint8_t getTypeTag() const = 0;

    /** This node only: sizeof-derived, owned vector heaps, child vector slots; not descendant objects. */
    virtual uint64_t inMemorySizeNoChildren() const = 0;

    /** Full subtree including this node (excludes shared_ptr targets). */
    virtual uint64_t inMemorySizeWithChildren() const { return inMemorySizeNoChildren(); }

    uint64_t getMemoryAddressId() const {
        return reinterpret_cast<uint64_t>(this);
    }

    static MixedCardsDeserializeData deserialize(const vector<byte>& buf);

private:
    static const vector<shared_ptr<MixedCardsRoundNode>> k_empty_children_;
    static const vector<int> k_empty_actions_;
};


struct MixedCardsDeserializeData {
    uint64_t original_id_;
    shared_ptr<MixedCardsRoundNode> node_;
    vector<int> children_actions_;
    vector<uint64_t> children_ids_;

    static void mergeChildren(
        unordered_map<uint64_t, MixedCardsDeserializeData>& nodes
    );
};

class NodeWithChildren : public MixedCardsRoundNode {
public:
    bool hasChildren() const override { return true; }
    
    NodeWithChildren() = default;
    ~NodeWithChildren() = default;

    const vector<shared_ptr<MixedCardsRoundNode>>& getChildren() const;
    const vector<int>& getLegalActions() const;

    void setChildren(
        vector<int> children_actions,
        vector<shared_ptr<MixedCardsRoundNode>> children
    );
    void addChild(int action, shared_ptr<MixedCardsRoundNode> child);
    shared_ptr<MixedCardsRoundNode> getChildByAction(int action) const;
    shared_ptr<MixedCardsRoundNode> getChildByIndex(size_t idx) const;

    uint64_t inMemorySizeWithChildren() const override;

protected:
    uint64_t childrenVectorsHeapBytes() const;

    vector<int> actions_;
    vector<shared_ptr<MixedCardsRoundNode>> children_;
};


class DecisionNode : public NodeWithChildren {
public:
    static constexpr uint8_t TYPE_TAG = 0;

    bool isDecision() const override { return true; }

    DecisionNode(
        Stage stage,
        int player_index,
        RoundActions action_history,
        uint8_t turn_live_index,
        uint8_t river_live_index
    );

    int getPlayerIndex() const;
    Stage getStage() const;
    const RoundActions& getActionHistory() const;

    uint8_t getTurnLiveIndex() const;
    uint8_t getRiverLiveIndex() const;

    vector<uint8_t> getCommunityCards(const LiveCardsHelper& live_cards_helper) const;

    uint8_t getTypeTag() const override { return TYPE_TAG; }

    uint64_t inMemorySizeNoChildren() const override;

    vector<byte> serialize() const override;
    static MixedCardsDeserializeData deserialize(const vector<byte>& bytes);

private:
    Stage stage_;
    int player_index_;
    RoundActions action_history_;
    uint8_t turn_live_index_;
    uint8_t river_live_index_;
};


class ChanceNode : public NodeWithChildren {
public:
    // actions are live indices of the turn and river cards
    explicit ChanceNode(
        uint8_t turn_live_index
    );
    
    static constexpr uint8_t TYPE_TAG = 1;

    bool isChance() const override { return true; }

    uint8_t getTypeTag() const override { return TYPE_TAG; }

    uint64_t inMemorySizeNoChildren() const override;

    vector<byte> serialize() const override;
    static MixedCardsDeserializeData deserialize(const vector<byte>& bytes);

    /** Used by `MixedCardsDeserializeData::mergeChildren`; index matches serialized child order. */
    void setChildAtIndexForDeserialize(size_t index, shared_ptr<MixedCardsRoundNode> child);

    // uniform probability for all children
    double getProbability() const { return children_.empty() ? 0.0 : 1.0 / children_.size(); }

    // legal actions are live indices of the turn and river cards
    // this function converts legal actions (live indiceds)
    // and returns the cards for each child
    vector<uint8_t> getChildrenCards(
        const LiveCardsHelper& live_cards_helper
    ) const;

    vector<double> getChildrenProbabilities(
        const LiveCardsHelper& live_cards_helper,
        const JointHandRange& range_info
    ) const;

    vector<pair<uint8_t, double>> getChildrenCardsProbs(
        const LiveCardsHelper& live_cards_helper,
        const JointHandRange& range_info
    ) const;

private:
    uint8_t turn_live_index_;
};


class TerminalNode : public MixedCardsRoundNode {
public:
    bool isTerminal() const override { return true; }

    TerminalNode() = default;
    ~TerminalNode() = default;

    vector<byte> serialize() const override = 0;
    uint8_t getTypeTag() const override = 0;
};


class TerminalNodeEquity : public TerminalNode {
public:
    static constexpr uint8_t TYPE_TAG = 2;

    bool isShowdown() const override { return true; }

    TerminalNodeEquity(
        const vector<Pot<double>>& contested_pots_bb,
        const vector<double>& player_bets_bb,
        uint8_t turn_live_index,
        uint8_t river_live_index
    );

    vector<double> getRoundEV(
        const vector<Hand>& seat_hands,
        const LiveCardsHelper& live_cards_helper,
        const IEquityMap& equity_map
    ) const;

    uint8_t getTypeTag() const override { return TYPE_TAG; }

    uint64_t inMemorySizeNoChildren() const override;

    vector<byte> serialize() const override;
    static MixedCardsDeserializeData deserialize(const vector<byte>& bytes);

private:
    vector<Pot<double>> contested_pots_bb_;
    vector<double> negative_bets_bb_;
    uint8_t turn_live_index_;
    uint8_t river_live_index_;
};


class TerminalNodeFold : public TerminalNode {
public:
    static constexpr uint8_t TYPE_TAG = 3;

    bool isShowdown() const override { return false; }

    TerminalNodeFold(
        const vector<Pot<double>>& contested_pots_bb,
        int winner_idx,
        const vector<double>& player_bets_bb
    );

    vector<double> getRoundEV() const;

    uint8_t getTypeTag() const override { return TYPE_TAG; }

    uint64_t inMemorySizeNoChildren() const override;

    vector<byte> serialize() const override;
    static MixedCardsDeserializeData deserialize(const vector<byte>& bytes);

private:
    explicit TerminalNodeFold(vector<double> equity_bb);

    vector<double> equity_;
};

}  // namespace mixed_cards
