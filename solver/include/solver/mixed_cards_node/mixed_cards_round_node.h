#pragma once

#include "hand_data/pot.h"
#include "solver/mixed_cards_node/mc_cards_data.h"
#include <cstddef>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>
#include "round_view/action_history.h"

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
    virtual bool isDecision() const { return false; }
    virtual bool isChance() const { return false; }
    virtual bool hasChildren() const { return false; }
    
    /*
    virtual const vector<shared_ptr<MixedCardsRoundNode>>& getChildren() const { 
        return k_empty_children_; 
    }
    virtual const vector<int>& getLegalActions() const { 
        return k_empty_actions_; 
    }

    virtual shared_ptr<MixedCardsRoundNode> getChildByAction(int action) const = 0;
    virtual shared_ptr<MixedCardsRoundNode> getChildByIndex(size_t idx) const = 0;

    virtual void setChildren(vector<int> actions, vector<shared_ptr<MixedCardsRoundNode>> children) = 0;
    virtual void addChild(int action, shared_ptr<MixedCardsRoundNode> child) = 0;
    */
    
    virtual vector<byte> serialize() const = 0;
    virtual uint8_t getTypeTag() const = 0;

    /** This node only: sizeof-derived, owned vector heaps, child vector slots; not descendant objects. */
    virtual uint64_t inMemorySizeNoChildren() const = 0;

    /** Full subtree including this node (excludes shared_ptr targets). */
    virtual uint64_t inMemorySizeWithChildren() const { return inMemorySizeNoChildren(); }

    uint64_t getMemoryAddressId() const {
        return reinterpret_cast<uint64_t>(this);
    }

    /** `cards_data` is the shared deal context (same as when the tree was built); not stored in the wire format. */
    static MixedCardsDeserializeData deserialize(
        const vector<byte>& buf,
        shared_ptr<CardsData> cards_data
    );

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
        CardsDataView cards_data_view
    );

    int getPlayerIndex() const;
    Stage getStage() const;
    const RoundActions& getActionHistory() const;
    const CardsDataView& getCardsDataView() const;

    uint8_t getTypeTag() const override { return TYPE_TAG; }

    uint64_t inMemorySizeNoChildren() const override;

    vector<byte> serialize() const override;
    static MixedCardsDeserializeData deserialize(
        const vector<byte>& bytes,
        shared_ptr<CardsData> cards_data
    );

private:
    Stage stage_;
    int player_index_;
    RoundActions action_history_;
    CardsDataView cards_data_view_;
};


class ChanceNode : public NodeWithChildren {
public:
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
};


class TerminalNode : public MixedCardsRoundNode {
public:

    bool isTerminal() const override { return true; }

    TerminalNode() = default;
    ~TerminalNode() = default;

    virtual vector<double> getRoundEV() const = 0;

    vector<byte> serialize() const override = 0;
    uint8_t getTypeTag() const override = 0;
};


class TerminalNodeEquity : public TerminalNode {
public:
    static constexpr uint8_t TYPE_TAG = 2;

    TerminalNodeEquity(
        const vector<Pot<double>>& contested_pots_bb,
        const vector<double>& player_bets_bb,
        shared_ptr<CardsData> cards_data,
        uint8_t turn_live_index,
        uint8_t river_live_index
    );

    vector<double> getRoundEV() const override;

    uint8_t getTypeTag() const override { return TYPE_TAG; }

    uint64_t inMemorySizeNoChildren() const override;

    vector<byte> serialize() const override;
    static MixedCardsDeserializeData deserialize(
        const vector<byte>& bytes,
        shared_ptr<CardsData> cards_data
    );

private:
    shared_ptr<CardsData> cards_data_;
    uint8_t turn_live_index_;
    uint8_t river_live_index_;
    vector<Pot<double>> contested_pots_bb_;
    vector<double> negative_bets_bb_;
};


class TerminalNodeFold : public TerminalNode {
public:
    static constexpr uint8_t TYPE_TAG = 3;

    TerminalNodeFold(
        const vector<Pot<double>>& contested_pots_bb,
        int winner_idx,
        const vector<double>& player_bets_bb
    );

    vector<double> getRoundEV() const override;

    uint8_t getTypeTag() const override { return TYPE_TAG; }

    uint64_t inMemorySizeNoChildren() const override;

    vector<byte> serialize() const override;
    static MixedCardsDeserializeData deserialize(const vector<byte>& bytes);

private:
    explicit TerminalNodeFold(vector<double> equity_bb);

    vector<double> equity_;
};

}  // namespace mixed_cards


