#pragma once

#include <vector>
#include <memory>
#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include "hand_data/pot.h"
#include "solver/infoset_data/cluster_cards_key.h"
#include "solver/infoset_data/hash_action_key.h"
#include "solver/infoset_data/infoset_key.h"
#include "solver/shared_data/cards_key_store.h"
#include "solver/shared_data/player_equity_store.h"
#include "solver/action_id_as_chips_rules.h"


using namespace std;

struct DeserializeData;

class HollowRoundNode {
public:
    virtual ~HollowRoundNode() = default;

    virtual bool isTerminal() const = 0;

    uint64_t getMemoryAddressId() const {
        return reinterpret_cast<uint64_t>(this);
    }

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
    int n_players;
    int starting_stack_bb;
    ActionIdAsChipsMapper::BetSizeRules bet_size_rules;
    shared_ptr<HollowRoundNode> root;
};

class SerializationUtils {
public:
    static uint64_t writeTreeToFile(
        const string& path,
        int n_players, int starting_stack_bb,
        const ActionIdAsChipsMapper::BetSizeRules& bet_size_rules,
        const shared_ptr<HollowRoundNode>& root = nullptr
    );

    static GameTreeData readTreeFromFile(const string& path);

    static void writeRulesToStream(ofstream& out, const ActionIdAsChipsMapper::BetSizeRules& rules);
    static ActionIdAsChipsMapper::BetSizeRules readRulesFromStream(ifstream& in);

    static void writeNodeToStream(ofstream& out, const HollowRoundNode& node);
    static DeserializeData readNodeFromStream(
        ifstream& in,
        shared_ptr<ClusterCardsKeyStore> cards_key_store,
        shared_ptr<PlayerEquityStore> player_equity_store
    );
};


class HollowActionNode : public HollowRoundNode {
public:
    static constexpr uint8_t TYPE_TAG = 0;

    using ISKey = InfoSetKey<ClusterCardsKey, HashActionKey>;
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

    ISKey getInfoSetKey() const;
    const HashActionKey& getActionKey() const;
    const vector<shared_ptr<HollowRoundNode>>& getChildren() const;
    const vector<int>& getChildrenActions() const;
    shared_ptr<HollowRoundNode> getChild(int action) const;
    int getCurrentPlayer() const;
    bool isTerminal() const override { return false; }

    vector<byte> serialize() const;

    static DeserializeData deserialize(
        const vector<byte>& bytes,
        shared_ptr<CKeyStore> cards_key_store
    );
private:
    Stage current_stage_;
    int current_player_idx_;

    HashActionKey action_key_;
    shared_ptr<ClusterCardsKeyStore> cards_key_store_;

    vector<int> children_actions_;
    // unordered_map<int, shared_ptr<HollowRoundNode>> children_;
    vector<shared_ptr<HollowRoundNode>> children_;
};


class HollowTerminalNode : public HollowRoundNode {
public:
    static constexpr uint8_t TYPE_TAG = 1;

    HollowTerminalNode(
        Stage stage,
        const vector<Pot>& contested_pots,
        const vector<int>& player_bets,
        shared_ptr<PlayerEquityStore> player_equity_store
    );

    vector<double> getRoundEV() const;
    vector<byte> serialize() const;
    static DeserializeData deserialize(
        const vector<byte>& bytes,
        shared_ptr<PlayerEquityStore> player_equity_store
    );

    bool isTerminal() const override { return true; }

    bool operator==(const HollowTerminalNode& other) const;
private:
    Stage stage_;
    vector<Pot> contested_pots_;
    vector<double> player_bets_negative_;

    shared_ptr<PlayerEquityStore> player_equity_store_;
};