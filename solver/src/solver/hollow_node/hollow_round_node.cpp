#include "solver/hollow_node/hollow_round_node.h"
#include "solver/serialization/binary_utils.h"
#include <algorithm>
#include <stdexcept>
#include <unordered_map>

DeserializeData HollowRoundNode::deserialize(
    const vector<byte>& buf,
    shared_ptr<ClusterCardsKeyStore> cards_key_store,
    shared_ptr<PlayerEquityStore> player_equity_store
) {
    uint8_t type_tag = static_cast<uint8_t>(buf[0]);
    if (type_tag == HollowActionNode::TYPE_TAG) {
        return HollowActionNode::deserialize(buf, cards_key_store);
    } else if (type_tag == HollowTerminalNodePotEquity::TYPE_TAG) {
        return HollowTerminalNodePotEquity::deserialize(buf, player_equity_store);
    } else if (type_tag == HollowTerminalNodeFold::TYPE_TAG) {
        return HollowTerminalNodeFold::deserialize(buf);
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
    action_key_(ActionHistoryKey::fromRoundActions(action_history)),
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


HollowActionNode::SKey HollowActionNode::getStrategyKey() const {
    CardsClusterKey cards_key = cards_key_store_->getCardsKey(
        current_stage_, current_player_idx_
    );
    
    return SKey(cards_key, action_key_);
}


const ActionHistoryKey& HollowActionNode::getActionKey() const {
    return action_key_;
}

const vector<shared_ptr<HollowRoundNode>>& HollowActionNode::getChildren() const {
    return children_;
}

const vector<int>& HollowActionNode::getChildrenActions() const {
    return children_actions_;
}

shared_ptr<HollowRoundNode> HollowActionNode::getChildByAction(int action) const {
    auto it = ranges::find(children_actions_, action); 
    if (it != children_actions_.end()) {
        auto idx = distance(children_actions_.begin(), it);
        return children_.at(idx);
    } else {
        throw std::out_of_range("Action not found in children_actions_");
    }
}

shared_ptr<HollowRoundNode> HollowActionNode::getChildByIndex(size_t idx) const {
    return children_.at(idx);
}

int HollowActionNode::getCurrentPlayer() const {
    return current_player_idx_;
}

Stage HollowActionNode::getCurrentStage() const {
    return current_stage_;
}

bool HollowActionNode::operator==(const HollowActionNode& other) const {
    if (cards_key_store_ != other.cards_key_store_
        || current_stage_ != other.current_stage_
        || current_player_idx_ != other.current_player_idx_
        || !(action_key_ == other.action_key_)
        || children_actions_ != other.children_actions_
        || children_.size() != other.children_.size()) {
        return false;
    }
    for (size_t i = 0; i < children_.size(); ++i) {
        if (!HollowRoundNode::hollowNodeEqual(*children_[i], *other.children_[i])) {
            return false;
        }
    }
    return true;
}

HollowTerminalNodePotEquity::HollowTerminalNodePotEquity(
    Stage stage,
    const vector<Pot<double>>& contested_pots_bb,
    const vector<double>& player_bets_bb,
    shared_ptr<PlayerEquityStore> player_equity_store
) : 
    stage_(stage),
    contested_pots_bb_(),
    player_bets_negative_(),
    player_equity_store_(player_equity_store)
{
    player_bets_negative_.reserve(player_bets_bb.size());
    for (double bb : player_bets_bb) {
        player_bets_negative_.push_back(-bb);
    }

    for (const Pot<double>& pot : contested_pots_bb) {
        if (pot.players.size() == 0) {
            throw logic_error("Pot has no players");
        } else if (pot.players.size() == 1) {
            // return back the uncalled bet    
            player_bets_negative_[pot.players[0]] += pot.amount;
        } else {
            // add the pot to the list of contested pots
            contested_pots_bb_.push_back(pot);
        }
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

vector<byte> HollowTerminalNodePotEquity::serialize() const {
    vector<byte> buf;

    BinaryUtils::append<uint8_t>(buf, TYPE_TAG);
    BinaryUtils::append<uint64_t>(buf, getMemoryAddressId());
    BinaryUtils::append<uint8_t>(buf, static_cast<uint8_t>(stage_));

    BinaryUtils::append<uint32_t>(buf, uint32_t(contested_pots_bb_.size()));
    for (const auto& pot : contested_pots_bb_) {
        BinaryUtils::append<uint32_t>(buf, uint32_t(pot.players.size()));
        for (int player_idx : pot.players) {
            BinaryUtils::append<int>(buf, player_idx);
        }
        BinaryUtils::append<double>(buf, pot.amount);
    }

    BinaryUtils::append<uint32_t>(buf, uint32_t(player_bets_negative_.size()));
    for (double neg_bet : player_bets_negative_) {
        BinaryUtils::append<double>(buf, -neg_bet);
    }

    return buf;
}

DeserializeData HollowTerminalNodePotEquity::deserialize(
    const vector<byte>& bytes,
    shared_ptr<PlayerEquityStore> player_equity_store
) {
    size_t idx = 0;

    uint8_t tag = BinaryUtils::read<uint8_t>(bytes, idx);
    if (tag != TYPE_TAG) {
        throw logic_error("Invalid type tag for HollowTerminalNodePotEquity: " + to_string(tag));
    }

    uint64_t original_id = BinaryUtils::read<uint64_t>(bytes, idx);
    auto stage = static_cast<Stage>(BinaryUtils::read<uint8_t>(bytes, idx));

    uint32_t num_pots = BinaryUtils::read<uint32_t>(bytes, idx);
    vector<Pot<double>> contested_pots_bb;
    for (uint32_t i = 0; i < num_pots; i++) {
        uint32_t num_players = BinaryUtils::read<uint32_t>(bytes, idx);
        vector<int> players;
        for (uint32_t j = 0; j < num_players; j++) {
            players.push_back(BinaryUtils::read<int>(bytes, idx));
        }
        double amount_bb = BinaryUtils::read<double>(bytes, idx);
        contested_pots_bb.emplace_back(players, amount_bb);
    }

    uint32_t num_bets = BinaryUtils::read<uint32_t>(bytes, idx);
    vector<double> player_bets_bb;
    for (uint32_t i = 0; i < num_bets; i++) {
        player_bets_bb.push_back(BinaryUtils::read<double>(bytes, idx));
    }

    auto node = make_shared<HollowTerminalNodePotEquity>(
        stage, contested_pots_bb, player_bets_bb, player_equity_store);
    return DeserializeData{original_id, node, {}, {}};
}

vector<double> HollowTerminalNodePotEquity::getRoundEV() const {
    vector<double> total_equity = player_bets_negative_;

    for (const Pot<double>& pot : contested_pots_bb_) {
        const vector<int>& players = pot.players;
        const vector<double>& pot_equity = player_equity_store_->getEquity(stage_, players);
        for (size_t i = 0; i < players.size(); ++i) {
            total_equity[players[i]] += pot_equity[i] * pot.amount;
        }
    }
    
    return total_equity;
}

vector<double> HollowTerminalNodePotEquity::getRoundEV(
    const vector<Hand>& seat_hands,
    span<const uint8_t> community_cards,
    const IEquityMap& equity_map
) const {
    if (community_cards.size() != nCardsOnStage(stage_)) {
        throw logic_error("Contested pots size does not match current stage");
    }

    vector<double> round_ev = player_bets_negative_;

    for (const Pot<double>& pot : contested_pots_bb_) {
        const vector<int>& players = pot.players;
        vector<Hand> hands;
        for (int player_idx : players) {
            const Hand& hand = seat_hands[player_idx];
            if (hand == EMPTY_HAND) {
                throw logic_error(
                    "TerminalNodeEquity::getRoundEV: "
                    "seat hand is empty for a player in a pot"
                );
            }
            hands.push_back(hand);
        }

        vector<double> eq = equity_map.calculateEquity(hands, community_cards);

        for (size_t i = 0; i < players.size(); ++i) {
            round_ev[players[i]] += eq[i] * pot.amount;
        }
    }

    return round_ev;
}

double HollowTerminalNodePotEquity::getPlayerEV(
    int player_idx,
    const vector<Hand>& seat_hands,
    span<const uint8_t> community_cards,
    const IEquityMap& equity_map
) const {
    if (community_cards.size() != nCardsOnStage(stage_)) {
        throw logic_error("Contested pots size does not match current stage");
    }

    double round_ev = player_bets_negative_[player_idx];

    for (const Pot<double>& pot : contested_pots_bb_) {
        const vector<int>& players = pot.players;
        const auto player_it = find(players.begin(), players.end(), player_idx);
        if (player_it == players.end()) {
            continue;
        }

        vector<Hand> hands;
        for (int idx : players) {
            const Hand& hand = seat_hands[idx];
            if (hand == EMPTY_HAND) {
                throw logic_error(
                    "TerminalNodeEquity::getPlayerEV: "
                    "seat hand is empty for a player in a pot"
                );
            }
            hands.push_back(hand);
        }
        size_t pot_player_idx = player_it - players.begin();
        vector<double> eq = equity_map.calculateEquity(hands, community_cards);
        round_ev += eq[pot_player_idx] * pot.amount;
    }

    return round_ev;
}


bool HollowTerminalNodePotEquity::operator==(const HollowTerminalNodePotEquity& other) const {
    return (
        stage_ == other.stage_ &&
        contested_pots_bb_ == other.contested_pots_bb_ &&
        player_bets_negative_ == other.player_bets_negative_ &&
        player_equity_store_ == other.player_equity_store_
    );
}

HollowTerminalNodeFold::HollowTerminalNodeFold(
    const vector<Pot<double>>& contested_pots_bb,
    int winner_idx,
    const vector<double>& player_bets_bb
) :
    equity_(player_bets_bb.size())
{
    for (size_t i = 0; i < player_bets_bb.size(); ++i) {
        equity_[i] = -player_bets_bb[i];
    }
    
    for (const Pot<double>& pot : contested_pots_bb) {
        bool winner_in_pot = ranges::contains(pot.players, winner_idx);
        if (winner_in_pot) { 
            equity_[winner_idx] += pot.amount;
        } else if (pot.players.size() == 1) { // return back the uncalled bet
            equity_[pot.players[0]] += pot.amount;
        } else {
            throw logic_error("Winner not in pot, pot of size > 1");
        }
    }
}

HollowTerminalNodeFold::HollowTerminalNodeFold(vector<double> equity) :
    equity_(std::move(equity)) {}

vector<double> HollowTerminalNodeFold::getRoundEV() const {
    return equity_;
}

double HollowTerminalNodeFold::getPlayerEV(int player_idx) const {
    return equity_[player_idx];
}

vector<byte> HollowTerminalNodeFold::serialize() const {
    vector<byte> buf;
    BinaryUtils::append<uint8_t>(buf, TYPE_TAG);
    BinaryUtils::append<uint64_t>(buf, getMemoryAddressId());
    BinaryUtils::append<uint32_t>(buf, uint32_t(equity_.size()));
    for (double x : equity_) {
        BinaryUtils::append<double>(buf, x);
    }
    return buf;
}

DeserializeData HollowTerminalNodeFold::deserialize(const vector<byte>& bytes) {
    size_t idx = 0;
    uint8_t tag = BinaryUtils::read<uint8_t>(bytes, idx);
    if (tag != TYPE_TAG) {
        throw logic_error("Invalid type tag for HollowTerminalNodeFold: " + to_string(tag));
    }
    uint64_t original_id = BinaryUtils::read<uint64_t>(bytes, idx);
    uint32_t n = BinaryUtils::read<uint32_t>(bytes, idx);
    vector<double> equity(n);
    for (uint32_t i = 0; i < n; ++i) {
        equity[i] = BinaryUtils::read<double>(bytes, idx);
    }
    auto node = make_shared<HollowTerminalNodeFold>(std::move(equity));

    return DeserializeData{original_id, node, {}, {}};
}

bool HollowTerminalNodeFold::operator==(const HollowTerminalNodeFold& other) const {
    return equity_ == other.equity_;
}

bool HollowRoundNode::hollowNodeEqual(const HollowRoundNode& a, const HollowRoundNode& b) {
    if (a.getTypeTag() != b.getTypeTag()) {
        return false;
    }
    switch (a.getTypeTag()) {
    case HollowActionNode::TYPE_TAG:
        return static_cast<const HollowActionNode&>(a) == static_cast<const HollowActionNode&>(b);
    case HollowTerminalNodeFold::TYPE_TAG:
        return static_cast<const HollowTerminalNodeFold&>(a)
            == static_cast<const HollowTerminalNodeFold&>(b);
    case HollowTerminalNodePotEquity::TYPE_TAG:
        return static_cast<const HollowTerminalNodePotEquity&>(a)
            == static_cast<const HollowTerminalNodePotEquity&>(b);
    default:
        return false;
    }
}