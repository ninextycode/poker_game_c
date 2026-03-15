#include "solver/hollow_round_node.h"
#include "solver/binary_utils.h"
#include <algorithm>
#include <fstream>
#include <queue>
#include <unordered_map>


DeserializeData SerializationUtils::readNodeFromStream(
    ifstream& in,
    shared_ptr<ClusterCardsKeyStore> cards_key_store,
    shared_ptr<PlayerEquityStore> player_equity_store
) {
    uint32_t buf_size = 0;
    in.read(reinterpret_cast<char*>(&buf_size), sizeof(buf_size));

    vector<byte> buf(buf_size);
    in.read(reinterpret_cast<char*>(buf.data()), buf_size);

    return HollowRoundNode::deserialize(buf, cards_key_store, player_equity_store);
}

void SerializationUtils::writeRulesToStream(
    ofstream& out, const ActionIdAsChipsMapper::BetSizeRules& rules
) {
    vector<byte> buf = rules.serialize();
    uint32_t buf_size = buf.size();
    out.write(reinterpret_cast<const char*>(&buf_size), sizeof(buf_size));
    out.write(reinterpret_cast<const char*>(buf.data()), buf_size);
}

ActionIdAsChipsMapper::BetSizeRules SerializationUtils::readRulesFromStream(ifstream& in) {
    uint32_t buf_size = 0;
    in.read(reinterpret_cast<char*>(&buf_size), sizeof(buf_size));

    vector<byte> buf(buf_size);
    in.read(reinterpret_cast<char*>(buf.data()), buf_size);

    return ActionIdAsChipsMapper::BetSizeRules::deserialize(buf);
}

void SerializationUtils::writeNodeToStream(ofstream& out, const HollowRoundNode& node) {
    vector<byte> buf = node.isTerminal()
        ? static_cast<const HollowTerminalNode&>(node).serialize()
        : static_cast<const HollowActionNode&>(node).serialize();

    uint32_t buf_size = buf.size();
    out.write(reinterpret_cast<const char*>(&buf_size), sizeof(buf_size));
    out.write(reinterpret_cast<const char*>(buf.data()), buf_size);
}

uint64_t SerializationUtils::writeTreeToFile(
    const string& path,
    int n_players, int starting_stack_bb,
    const ActionIdAsChipsMapper::BetSizeRules& bet_size_rules,
    const shared_ptr<HollowRoundNode>& root
) {
    ofstream out(path, ios::binary);
    if (!out) {
        throw runtime_error("Cannot open file for writing: " + path);
    }

    out.write(reinterpret_cast<const char*>(&n_players), sizeof(n_players));
    out.write(reinterpret_cast<const char*>(&starting_stack_bb), sizeof(starting_stack_bb));
    writeRulesToStream(out, bet_size_rules);

    uint64_t num_nodes = 0;

    if (!root) {
        out.write(reinterpret_cast<const char*>(&num_nodes), sizeof(num_nodes));
        return 0;
    }

    auto count_pos = out.tellp();
    out.write(reinterpret_cast<const char*>(&num_nodes), sizeof(num_nodes));

    queue<shared_ptr<HollowRoundNode>> q;
    q.push(root);

    while (!q.empty()) {
        auto node = q.front();
        q.pop();
        ++num_nodes;

        writeNodeToStream(out, *node);

        if (!node->isTerminal()) {
            auto* action = static_cast<HollowActionNode*>(node.get());
            for (auto& child : action->getChildren()) {
                q.push(child);
            }
        }
    }

    out.seekp(count_pos);
    out.write(reinterpret_cast<const char*>(&num_nodes), sizeof(num_nodes));
    return num_nodes;
}

GameTreeData SerializationUtils::readTreeFromFile(const string& path) {
    ifstream in(path, ios::binary);
    if (!in) {
        throw runtime_error("Cannot open file for reading: " + path);
    }

    int n_players = 0;
    in.read(reinterpret_cast<char*>(&n_players), sizeof(n_players));

    int starting_stack_bb = 0;
    in.read(reinterpret_cast<char*>(&starting_stack_bb), sizeof(starting_stack_bb));

    auto bet_size_rules = readRulesFromStream(in);

    uint64_t num_nodes = 0;
    in.read(reinterpret_cast<char*>(&num_nodes), sizeof(num_nodes));

    shared_ptr<ClusterCardsKeyStore> cards_key_store(nullptr);
    shared_ptr<PlayerEquityStore> player_equity_store(nullptr);

    unordered_map<uint64_t, DeserializeData> nodes;
    uint64_t root_id = 0;

    for (uint64_t i = 0; i < num_nodes; i++) {
        DeserializeData data = readNodeFromStream(
            in, cards_key_store, player_equity_store
        );

        if (i == 0) {
            root_id = data.original_id_;
        }
        nodes[data.original_id_] = std::move(data);
    }

    if (num_nodes == 0) {
        return GameTreeData{n_players, starting_stack_bb, bet_size_rules, nullptr};
    }

    DeserializeData::mergeChildren(nodes);
    return GameTreeData{n_players, starting_stack_bb, bet_size_rules, nodes.at(root_id).node_};
}

DeserializeData HollowRoundNode::deserialize(
    const vector<byte>& buf,
    shared_ptr<ClusterCardsKeyStore> cards_key_store,
    shared_ptr<PlayerEquityStore> player_equity_store
) {
    uint8_t type_tag = static_cast<uint8_t>(buf[0]);
    if (type_tag == HollowActionNode::TYPE_TAG) {
        return HollowActionNode::deserialize(buf, cards_key_store);
    } else if (type_tag == HollowTerminalNode::TYPE_TAG) {
        return HollowTerminalNode::deserialize(buf, player_equity_store);
    } else {
        throw logic_error("Invalid type tag for HollowRoundNode: " + to_string(type_tag));
    }
}


HollowActionNode::HollowActionNode(
    Stage current_stage,
    int current_player_idx,
    const RoundActions& action_history,
    shared_ptr<ClusterCardsKeyStore> cards_key_store,
    const vector<int>& children_actions,
    const vector<shared_ptr<HollowRoundNode>>& children
) : 
    current_stage_(current_stage),
    current_player_idx_(current_player_idx),
    action_key_(action_history),
    cards_key_store_(cards_key_store),
    children_actions_(),
    children_()
{
    setChildren(children_actions, children);
}

void HollowActionNode::setChildren(
    const vector<int>& children_actions,
    const vector<shared_ptr<HollowRoundNode>>& children
) {
    if (children_actions.size() != children.size()) {
        throw logic_error("Children actions and children must have the same size");
    }
    
    for (size_t i = 0; i < children_actions.size(); i++) {
        addChild(children_actions[i], children[i]);
    }
}

void HollowActionNode::addChild(int action, shared_ptr<HollowRoundNode> child) {
    if (ranges::contains(children_, child)) {
        throw logic_error("Child with action " + to_string(action) + " already exists");
    }
    // children_[action] = child;
    children_actions_.push_back(action);
    children_.push_back(child);
}


HollowActionNode::ISKey HollowActionNode::getInfoSetKey() const {
    ClusterCardsKey cards_key = cards_key_store_->getCardsKey(current_stage_, current_player_idx_);
    
    return ISKey(cards_key, action_key_);
}


const HashActionKey& HollowActionNode::getActionKey() const {
    return action_key_;
}

const vector<shared_ptr<HollowRoundNode>>& HollowActionNode::getChildren() const {
    return children_;
}

const vector<int>& HollowActionNode::getChildrenActions() const {
    return children_actions_;
}

shared_ptr<HollowRoundNode> HollowActionNode::getChild(int action) const {
    auto it = ranges::find(children_actions_, action); 
    if (it != children_actions_.end()) {
        auto idx = distance(children_actions_.begin(), it);
        return children_.at(idx);
    } else {
        throw std::out_of_range("Action not found in children_actions_");
    }
}

int HollowActionNode::getCurrentPlayer() const {
    return current_player_idx_;
}

HollowTerminalNode::HollowTerminalNode(
    Stage stage,
    const vector<Pot>& contested_pots,
    const vector<int>& player_bets,
    shared_ptr<PlayerEquityStore> player_equity_store
) : 
    stage_(stage),
    contested_pots_(contested_pots),
    player_bets_negative_(),
    player_equity_store_(player_equity_store)
{
    for (size_t player_idx = 0; player_idx < player_bets.size(); player_idx++) {
        player_bets_negative_.push_back(-player_bets[player_idx]);
    }
}

vector<byte> HollowActionNode::serialize() const {
    vector<byte> buf;

    BinaryUtils::append<uint8_t>(buf, TYPE_TAG);
    BinaryUtils::append<uint64_t>(buf, getMemoryAddressId());
    BinaryUtils::append<uint8_t>(buf, static_cast<uint8_t>(current_stage_));
    BinaryUtils::append<int>(buf, current_player_idx_);
    BinaryUtils::appendRoundActions(buf, action_key_.getActionHistory());

    BinaryUtils::append<int>(buf, static_cast<int>(children_.size()));
    for (size_t i = 0; i < children_.size(); i++) {
        BinaryUtils::append<int>(buf, children_actions_[i]);
        BinaryUtils::append<uint64_t>(buf, children_[i]->getMemoryAddressId());
    }

    return buf;
}

DeserializeData HollowActionNode::deserialize(
    const vector<byte>& bytes,
    shared_ptr<CKeyStore> cards_key_store
) {
    size_t idx = 0;

    uint8_t tag = BinaryUtils::read<uint8_t>(bytes, idx);
    if (tag != TYPE_TAG) {
        throw logic_error("Invalid type tag for HollowActionNode: " + to_string(tag));
    }

    uint64_t original_id = BinaryUtils::read<uint64_t>(bytes, idx);
    auto stage = static_cast<Stage>(BinaryUtils::read<uint8_t>(bytes, idx));
    int player_idx = BinaryUtils::read<int>(bytes, idx);
    RoundActions action_history = BinaryUtils::readRoundActions(bytes, idx);

    int num_children = BinaryUtils::read<int>(bytes, idx);
    vector<int> children_actions;
    vector<uint64_t> children_ids;
    for (int i = 0; i < num_children; i++) {
        children_actions.push_back(BinaryUtils::read<int>(bytes, idx));
        children_ids.push_back(BinaryUtils::read<uint64_t>(bytes, idx));
    }

    auto node = make_shared<HollowActionNode>(
        stage, player_idx, action_history, cards_key_store
    );

    return DeserializeData{original_id, node, children_actions, children_ids};
}

void DeserializeData::mergeChildren(
    unordered_map<uint64_t, DeserializeData>& nodes
) {
    for (auto& [id, data] : nodes) {
        for (size_t i = 0; i < data.children_ids_.size(); i++) {
            uint64_t child_id = data.children_ids_[i];
            int action = data.children_actions_[i];

            auto it = nodes.find(child_id);
            if (it == nodes.end()) {
                throw logic_error("Child with id " + to_string(child_id) + " not found");
            }

            auto* action_node = dynamic_cast<HollowActionNode*>(data.node_.get());
            if (!action_node) {
                throw logic_error("Node with id " + to_string(id) + " is not an action node");
            }
            action_node->addChild(action, it->second.node_);
        }
    }
}

vector<byte> HollowTerminalNode::serialize() const {
    vector<byte> buf;

    BinaryUtils::append<uint8_t>(buf, TYPE_TAG);
    BinaryUtils::append<uint64_t>(buf, getMemoryAddressId());
    BinaryUtils::append<uint8_t>(buf, static_cast<uint8_t>(stage_));

    BinaryUtils::append<int>(buf, static_cast<int>(contested_pots_.size()));
    for (const auto& pot : contested_pots_) {
        BinaryUtils::append<int>(buf, static_cast<int>(pot.players.size()));
        for (int player_idx : pot.players) {
            BinaryUtils::append<int>(buf, player_idx);
        }
        BinaryUtils::append<int>(buf, pot.amount);
    }

    BinaryUtils::append<int>(buf, static_cast<int>(player_bets_negative_.size()));
    for (double neg_bet : player_bets_negative_) {
        BinaryUtils::append<int>(buf, static_cast<int>(-neg_bet));
    }

    return buf;
}

DeserializeData HollowTerminalNode::deserialize(
    const vector<byte>& bytes,
    shared_ptr<PlayerEquityStore> player_equity_store
) {
    size_t idx = 0;

    uint8_t tag = BinaryUtils::read<uint8_t>(bytes, idx);
    if (tag != TYPE_TAG) {
        throw logic_error("Invalid type tag for HollowTerminalNode: " + to_string(tag));
    }

    uint64_t original_id = BinaryUtils::read<uint64_t>(bytes, idx);
    auto stage = static_cast<Stage>(BinaryUtils::read<uint8_t>(bytes, idx));

    int num_pots = BinaryUtils::read<int>(bytes, idx);
    vector<Pot> contested_pots;
    for (int i = 0; i < num_pots; i++) {
        int num_players = BinaryUtils::read<int>(bytes, idx);
        vector<int> players;
        for (int j = 0; j < num_players; j++) {
            players.push_back(BinaryUtils::read<int>(bytes, idx));
        }
        int amount = BinaryUtils::read<int>(bytes, idx);
        contested_pots.emplace_back(players, amount);
    }

    int num_bets = BinaryUtils::read<int>(bytes, idx);
    vector<int> player_bets;
    for (int i = 0; i < num_bets; i++) {
        player_bets.push_back(BinaryUtils::read<int>(bytes, idx));
    }

    auto node = make_shared<HollowTerminalNode>(stage, contested_pots, player_bets, player_equity_store);
    return DeserializeData{original_id, node, {}, {}};
}

vector<double> HollowTerminalNode::getRoundEV() const {
    vector<double> total_equity = player_bets_negative_;

    for (const Pot& pot : contested_pots_) {
        const vector<int>& players = pot.players;

        vector<double> pot_equity = player_equity_store_->getEquity(stage_, players);

        for (const int& player_idx : players) {
            total_equity[player_idx] += pot_equity[player_idx] * pot.amount;
        }
    }

    return total_equity;
}

bool HollowTerminalNode::operator==(const HollowTerminalNode& other) const {
    return (
        stage_ == other.stage_ && 
        contested_pots_ == other.contested_pots_ && 
        player_bets_negative_ == other.player_bets_negative_ &&
        player_equity_store_ == other.player_equity_store_
    );
}