#pragma once

#include <vector>
#include <memory>
#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include "round_view/round_infoset.h"
#include "solver/game_node/action_id_as_chips_rules.h"

using namespace std;

struct MinimalDeserializeData;

/** Hollow-style game tree node without shared cards/equity stores — decision infosets and payoffs are stored inline. */
class MinimalRoundNode {
public:
    virtual ~MinimalRoundNode() = default;

    virtual bool isTerminal() const = 0;

    virtual vector<byte> serialize() const = 0;

    virtual uint8_t getTypeTag() const = 0;

    /** When true, CFR should not update regrets at this node (fixed / single-outcome pipeline). */
    virtual bool isFixed() const { return false; }

    uint64_t getMemoryAddressId() const {
        return reinterpret_cast<uint64_t>(this);
    }

    static bool minimalNodeEqual(const MinimalRoundNode& a, const MinimalRoundNode& b);

    static MinimalDeserializeData deserialize(const vector<byte>& buf);
};


struct MinimalDeserializeData {
    uint64_t original_id_;
    shared_ptr<MinimalRoundNode> node_;
    vector<int> children_actions_;
    vector<uint64_t> children_ids_;

    static void mergeChildren(unordered_map<uint64_t, MinimalDeserializeData>& nodes);
};


struct MinimalGameTreeData {
    int n_players;
    int starting_stack_bb;
    ActionIdAsChipsMapper::BetSizeRules bet_size_rules;
    shared_ptr<MinimalRoundNode> root;
};


class MinimalActionNode : public MinimalRoundNode {
public:
    static constexpr uint8_t TYPE_TAG = 0;

    MinimalActionNode(
        RoundInfoSet info_set,
        const vector<int>& children_actions = {},
        const vector<shared_ptr<MinimalRoundNode>>& children = {}
    );

    void setChildren(
        const vector<int>& children_actions,
        const vector<shared_ptr<MinimalRoundNode>>& children
    );

    void addChild(int action, shared_ptr<MinimalRoundNode> child);

    const RoundInfoSet& getRoundInfoSet() const { return info_set_; }

    const vector<shared_ptr<MinimalRoundNode>>& getChildren() const;
    const vector<int>& getChildrenActions() const;
    shared_ptr<MinimalRoundNode> getChildByAction(int action) const;
    shared_ptr<MinimalRoundNode> getChildByIndex(size_t idx) const;

    bool isTerminal() const override { return false; }

    uint8_t getTypeTag() const override { return TYPE_TAG; }

    bool operator==(const MinimalActionNode& other) const;

    vector<byte> serialize() const override;

    static MinimalDeserializeData deserialize(const vector<byte>& bytes);

private:
    RoundInfoSet info_set_;

    vector<int> children_actions_;
    vector<shared_ptr<MinimalRoundNode>> children_;
};


/** Chance / nature node: branches labeled by outcome action id with probabilities (cf. `RoundNode::getChanceProbabilities`). */
class MinimalChanceNode : public MinimalRoundNode {
public:
    static constexpr uint8_t TYPE_TAG = 3;

    MinimalChanceNode(
        vector<double> outcome_probabilities,
        const vector<int>& outcome_actions,
        const vector<shared_ptr<MinimalRoundNode>>& children = {}
    );

    void setOutcomes(
        vector<double> outcome_probabilities,
        const vector<int>& outcome_actions,
        const vector<shared_ptr<MinimalRoundNode>>& children
    );

    void addOutcome(int action, double probability, shared_ptr<MinimalRoundNode> child);

    const vector<double>& getOutcomeProbabilities() const { return outcome_probabilities_; }
    const vector<int>& getOutcomeActions() const { return outcome_actions_; }
    const vector<shared_ptr<MinimalRoundNode>>& getChildren() const { return children_; }
    shared_ptr<MinimalRoundNode> getChildByAction(int action) const;
    shared_ptr<MinimalRoundNode> getChildByIndex(size_t idx) const;

    bool isTerminal() const override { return false; }

    uint8_t getTypeTag() const override { return TYPE_TAG; }

    bool operator==(const MinimalChanceNode& other) const;

    vector<byte> serialize() const override;
    static MinimalDeserializeData deserialize(const vector<byte>& bytes);

    /** Used by `MinimalDeserializeData::mergeChildren`; index matches serialized outcome order. */
    void setChildAtIndexForDeserialize(size_t index, shared_ptr<MinimalRoundNode> child);

private:
    vector<double> outcome_probabilities_;
    vector<int> outcome_actions_;
    vector<shared_ptr<MinimalRoundNode>> children_;
};

/**
 * Inactive preflop seat: advance `RoundNode::hands_deal_counter` without dealing hole cards
 * (`RoundNode::skipDealHand`). Does not remove cards from the deck (unlike a one-outcome chance).
 * CFR should treat as fixed (`isFixed`).
 */
class MSkipHandDealNode : public MinimalRoundNode {
public:
    static constexpr uint8_t TYPE_TAG = 4;

    /** `child` may be null only while deserializing before `setChildForDeserialize`. */
    explicit MSkipHandDealNode(shared_ptr<MinimalRoundNode> child);

    const shared_ptr<MinimalRoundNode>& getChild() const { return child_; }

    bool isTerminal() const override { return false; }

    uint8_t getTypeTag() const override { return TYPE_TAG; }

    bool isFixed() const override { return true; }

    bool operator==(const MSkipHandDealNode& other) const;

    vector<byte> serialize() const override;
    static MinimalDeserializeData deserialize(const vector<byte>& bytes);

    void setChildForDeserialize(shared_ptr<MinimalRoundNode> child);

private:
    shared_ptr<MinimalRoundNode> child_;
};


/** Leaf: final per-player utilities in big blinds (fold equity, showdown splits, etc.). */
class MinimalTerminalNode : public MinimalRoundNode {
public:
    static constexpr uint8_t TYPE_TAG = 1;
    /** Legacy fold-terminal tag; deserialize accepts both 1 and 2 (same payload layout as tag 1). */
    static constexpr uint8_t LEGACY_TYPE_TAG_FOLD = 2;

    explicit MinimalTerminalNode(vector<double> utilities_bb);

    vector<double> getRoundEV() const { return utilities_bb_; }
    const vector<double>& utilities() const { return utilities_bb_; }

    bool isTerminal() const override { return true; }

    uint8_t getTypeTag() const override { return TYPE_TAG; }

    bool operator==(const MinimalTerminalNode& other) const;

    vector<byte> serialize() const override;
    static MinimalDeserializeData deserialize(const vector<byte>& bytes);

private:
    vector<double> utilities_bb_;
};
