#include "solver/mixed_cards_node/mixed_cards_round_node.h"
#include "solver/binary_utils/binary_utils.h"
#include <algorithm>
#include <iterator>
#include <ranges>
#include <stdexcept>
#include <unordered_map>

namespace mixed_cards {

MixedCardsDeserializeData MixedCardsRoundNode::deserialize(
    const vector<byte>& buf,
    shared_ptr<CardsData> cards_data
) {
    uint8_t type_tag = static_cast<uint8_t>(buf[0]);
    if (type_tag == DecisionNode::TYPE_TAG) {
        return DecisionNode::deserialize(buf, std::move(cards_data));
    }
    if (type_tag == ChanceNode::TYPE_TAG) {
        return ChanceNode::deserialize(buf);
    }
    if (type_tag == TerminalNodeEquity::TYPE_TAG) {
        return TerminalNodeEquity::deserialize(buf, std::move(cards_data));
    }
    if (type_tag == TerminalNodeFold::TYPE_TAG) {
        return TerminalNodeFold::deserialize(buf);
    }
    throw logic_error("Invalid type tag for MixedCardsRoundNode: " + to_string(type_tag));
}

void MixedCardsDeserializeData::mergeChildren(
    unordered_map<uint64_t, MixedCardsDeserializeData>& nodes
) {
    for (auto& [id, data] : nodes) {
        for (size_t i = 0; i < data.children_ids_.size(); i++) {
            uint64_t child_id = data.children_ids_[i];
            int action = data.children_actions_[i];
            auto it = nodes.find(child_id);
            if (it == nodes.end()) {
                throw logic_error("Child with id " + to_string(child_id) + " not found");
            }
            if (auto* decision = dynamic_cast<DecisionNode*>(data.node_.get())) {
                decision->addChild(action, it->second.node_);
            } else if (auto* chance = dynamic_cast<ChanceNode*>(data.node_.get())) {
                (void)action;
                chance->setChildAtIndexForDeserialize(i, it->second.node_);
            } else {
                throw logic_error("Node with id " + to_string(id) + " is not a branching mixed-cards node");
            }
        }
    }
}

DecisionNode::DecisionNode(
    Stage stage, 
    int player_index,
    RoundActions action_history,
    CardsDataView cards_data_view
) :
    MixedCardsRoundNode(),
    stage_(stage),
    player_index_(player_index),
    action_history_(action_history),
    cards_data_view_(cards_data_view)
{
}

int DecisionNode::getPlayerIndex() const {
    return player_index_;
}

Stage DecisionNode::getStage() const {
    return stage_;
}

const RoundActions& DecisionNode::getActionHistory() const {
    return action_history_;
}

const CardsDataView& DecisionNode::getCardsDataView() const {
    return cards_data_view_;
}

void DecisionNode::setChildren(
    vector<int> children_actions,
    vector<shared_ptr<MixedCardsRoundNode>> children) {
    if (children_actions.size() != children.size()) {
        throw logic_error("DecisionNode: children_actions and children size mismatch");
    }
    children_actions_ = std::move(children_actions);
    children_ = std::move(children);
}

void DecisionNode::addChild(int action, shared_ptr<MixedCardsRoundNode> child) {
    if (ranges::contains(children_, child)) {
        throw logic_error("DecisionNode: duplicate child pointer");
    }
    children_actions_.push_back(action);
    children_.push_back(std::move(child));
}

const vector<shared_ptr<MixedCardsRoundNode>>& DecisionNode::getChildren() const {
    return children_;
}

const vector<int>& DecisionNode::getLegalActions() const {
    return children_actions_;
}

shared_ptr<MixedCardsRoundNode> DecisionNode::getChildByAction(int action) const {
    auto it = ranges::find(children_actions_, action);
    if (it != children_actions_.end()) {
        auto i = static_cast<size_t>(distance(children_actions_.begin(), it));
        return children_.at(i);
    }
    throw out_of_range("DecisionNode: action not found");
}

shared_ptr<MixedCardsRoundNode> DecisionNode::getChildByIndex(size_t idx) const {
    return children_.at(idx);
}

vector<byte> DecisionNode::serialize() const {
    vector<byte> buf;
    BinaryUtils::append<uint8_t>(buf, TYPE_TAG);
    BinaryUtils::append<uint64_t>(buf, getMemoryAddressId());
    BinaryUtils::append<uint8_t>(buf, static_cast<uint8_t>(stage_));
    BinaryUtils::append<int>(buf, player_index_);
    BinaryUtils::appendRoundActions(buf, action_history_);
    BinaryUtils::append<uint8_t>(buf, cards_data_view_.getTurnLiveIndex());
    BinaryUtils::append<uint8_t>(buf, cards_data_view_.getRiverLiveIndex());

    BinaryUtils::append<int>(buf, static_cast<int>(children_.size()));
    for (size_t i = 0; i < children_.size(); i++) {
        BinaryUtils::append<int>(buf, children_actions_[i]);
        BinaryUtils::append<uint64_t>(buf, children_[i]->getMemoryAddressId());
    }
    return buf;
}

MixedCardsDeserializeData DecisionNode::deserialize(
    const vector<byte>& bytes,
    shared_ptr<CardsData> cards_data
) {
    size_t idx = 0;
    uint8_t tag = BinaryUtils::read<uint8_t>(bytes, idx);
    if (tag != TYPE_TAG) {
        throw logic_error("Invalid type tag for DecisionNode: " + to_string(tag));
    }
    uint64_t original_id = BinaryUtils::read<uint64_t>(bytes, idx);
    auto stage = static_cast<Stage>(BinaryUtils::read<uint8_t>(bytes, idx));
    int player_index = BinaryUtils::read<int>(bytes, idx);
    RoundActions action_history = BinaryUtils::readRoundActions(bytes, idx);
    uint8_t turn_live = BinaryUtils::read<uint8_t>(bytes, idx);
    uint8_t river_live = BinaryUtils::read<uint8_t>(bytes, idx);

    int num_children = BinaryUtils::read<int>(bytes, idx);
    vector<int> children_actions;
    vector<uint64_t> children_ids;
    children_actions.reserve(static_cast<size_t>(num_children));
    children_ids.reserve(static_cast<size_t>(num_children));
    for (int i = 0; i < num_children; i++) {
        children_actions.push_back(BinaryUtils::read<int>(bytes, idx));
        children_ids.push_back(BinaryUtils::read<uint64_t>(bytes, idx));
    }

    if (!cards_data) {
        throw logic_error("DecisionNode::deserialize requires non-null cards_data");
    }
    CardsDataView view(
        *cards_data,
        player_index,
        stage,
        turn_live,
        river_live
    );
    auto node = make_shared<DecisionNode>(stage, player_index, std::move(action_history), std::move(view));
    return MixedCardsDeserializeData{original_id, node, std::move(children_actions), std::move(children_ids)};
}


shared_ptr<MixedCardsRoundNode> ChanceNode::getChildByAction(int action) const {
    auto it = ranges::find(actions_, action);
    if (it != actions_.end()) {
        auto i = static_cast<size_t>(distance(actions_.begin(), it));
        return children_.at(i);
    }
    throw out_of_range("ChanceNode: action not found");
}

shared_ptr<MixedCardsRoundNode> ChanceNode::getChildByIndex(size_t idx) const {
    return children_.at(idx);
}

const vector<shared_ptr<MixedCardsRoundNode>>& ChanceNode::getChildren() const {
    return children_;
}

const vector<int>& ChanceNode::getLegalActions() const {
    return actions_;
}

void ChanceNode::addChild(int action, shared_ptr<MixedCardsRoundNode> child) {
    if (ranges::contains(children_, child)) {
        throw logic_error("ChanceNode: duplicate child pointer");
    }
    actions_.push_back(action);
    children_.push_back(std::move(child));
}

void ChanceNode::setChildren(
    vector<int> actions,
    vector<shared_ptr<MixedCardsRoundNode>> children) {
    if (actions.size() != children.size()) {
        throw logic_error("ChanceNode: actions and children size mismatch");
    }
    actions_ = std::move(actions);
    children_ = std::move(children);
}

vector<byte> ChanceNode::serialize() const {
    vector<byte> buf;
    BinaryUtils::append<uint8_t>(buf, TYPE_TAG);
    BinaryUtils::append<uint64_t>(buf, getMemoryAddressId());
    const int n = static_cast<int>(actions_.size());
    BinaryUtils::append<int>(buf, n);
    for (int i = 0; i < n; ++i) {
        BinaryUtils::append<int>(buf, actions_[static_cast<size_t>(i)]);
    }
    for (int i = 0; i < n; ++i) {
        BinaryUtils::append<uint64_t>(buf, children_[static_cast<size_t>(i)]->getMemoryAddressId());
    }
    return buf;
}

MixedCardsDeserializeData ChanceNode::deserialize(const vector<byte>& bytes) {
    size_t idx = 0;
    uint8_t tag = BinaryUtils::read<uint8_t>(bytes, idx);
    if (tag != TYPE_TAG) {
        throw logic_error("Invalid type tag for ChanceNode: " + to_string(tag));
    }
    uint64_t original_id = BinaryUtils::read<uint64_t>(bytes, idx);
    int n = BinaryUtils::read<int>(bytes, idx);
    vector<int> actions(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
        actions[static_cast<size_t>(i)] = BinaryUtils::read<int>(bytes, idx);
    }
    vector<uint64_t> child_ids(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
        child_ids[static_cast<size_t>(i)] = BinaryUtils::read<uint64_t>(bytes, idx);
    }
    vector<shared_ptr<MixedCardsRoundNode>> placeholders(static_cast<size_t>(n));
    auto node = make_shared<ChanceNode>();
    node->setChildren(std::move(actions), std::move(placeholders));
    return MixedCardsDeserializeData{original_id, node, node->getLegalActions(), std::move(child_ids)};
}

void ChanceNode::setChildAtIndexForDeserialize(size_t index, shared_ptr<MixedCardsRoundNode> child) {
    if (index >= children_.size()) {
        throw out_of_range("ChanceNode::setChildAtIndexForDeserialize");
    }
    if (children_[index] != nullptr) {
        throw logic_error("ChanceNode: duplicate merge at index");
    }
    children_[index] = std::move(child);
}


shared_ptr<MixedCardsRoundNode> TerminalNode::getChildByAction(int /*action*/) const {
    return nullptr;
}

shared_ptr<MixedCardsRoundNode> TerminalNode::getChildByIndex(size_t idx) const {
    return getChildren().at(idx);
}

const vector<shared_ptr<MixedCardsRoundNode>>& TerminalNode::getChildren() const {
    static const vector<shared_ptr<MixedCardsRoundNode>> empty_children;
    return empty_children;
}

const vector<int>& TerminalNode::getLegalActions() const {
    static const vector<int> empty_actions;
    return empty_actions;
}

void TerminalNode::setChildren(
    vector<int> /*actions*/,
    vector<shared_ptr<MixedCardsRoundNode>> /*children*/) {
    throw logic_error("TerminalNode: cannot set children");
}

void TerminalNode::addChild(int /*action*/, shared_ptr<MixedCardsRoundNode> /*child*/) {
    throw logic_error("TerminalNode: cannot add child");
}


TerminalNodeFold::TerminalNodeFold(
    const vector<Pot<double>>& contested_pots_bb,
    int winner_idx,
    const vector<double>& player_bets_bb
) :
    TerminalNode(),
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

vector<double> TerminalNodeFold::getRoundEV() const {
    return equity_;
}

TerminalNodeFold::TerminalNodeFold(vector<double> equity_bb)
    : TerminalNode(),
      equity_(std::move(equity_bb)) {}

vector<byte> TerminalNodeFold::serialize() const {
    vector<byte> buf;
    BinaryUtils::append<uint8_t>(buf, TYPE_TAG);
    BinaryUtils::append<uint64_t>(buf, getMemoryAddressId());
    BinaryUtils::append<int>(buf, static_cast<int>(equity_.size()));
    for (double x : equity_) {
        BinaryUtils::append<double>(buf, x);
    }
    return buf;
}

MixedCardsDeserializeData TerminalNodeFold::deserialize(const vector<byte>& bytes) {
    size_t idx = 0;
    uint8_t tag = BinaryUtils::read<uint8_t>(bytes, idx);
    if (tag != TYPE_TAG) {
        throw logic_error("Invalid type tag for TerminalNodeFold: " + to_string(tag));
    }
    uint64_t original_id = BinaryUtils::read<uint64_t>(bytes, idx);
    int n = BinaryUtils::read<int>(bytes, idx);
    vector<double> equity(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
        equity[static_cast<size_t>(i)] = BinaryUtils::read<double>(bytes, idx);
    }
    auto node = shared_ptr<TerminalNodeFold>(new TerminalNodeFold(std::move(equity)));
    return MixedCardsDeserializeData{original_id, node, {}, {}};
}

TerminalNodeEquity::TerminalNodeEquity(
    const vector<Pot<double>>& contested_pots_bb,
    const vector<double>& player_bets_bb,
    shared_ptr<CardsData> cards_data,
    uint8_t turn_live_index,
    uint8_t river_live_index
) :
    TerminalNode(),
    cards_data_(cards_data),
    turn_live_index_(turn_live_index),
    river_live_index_(river_live_index),
    contested_pots_bb_(contested_pots_bb),
    negative_bets_bb_(player_bets_bb.size())
{
    for (size_t i = 0; i < player_bets_bb.size(); ++i) {
        negative_bets_bb_[i] = -player_bets_bb[i];
    }
}

vector<double> TerminalNodeEquity::getRoundEV() const {
    vector<double> round_ev(negative_bets_bb_.size(), 0.0);

    for (const Pot<double>& pot : contested_pots_bb_) {
        const vector<int>& players = pot.players;
        if (players.size() < 2) {
            round_ev[players[0]] += pot.amount;
        } else {
            vector<Hand> hands;
            for (int player : players) {
                hands.push_back(cards_data_->getHand(player));
            }
            
            vector<double> pot_equity = cards_data_->getEquity(players, turn_live_index_, river_live_index_);
            
            for (size_t i = 0; i < players.size(); ++i) {
                round_ev[players[i]] += pot_equity[i] * pot.amount;
            }
        }
    }

    return round_ev;
}

vector<byte> TerminalNodeEquity::serialize() const {
    vector<byte> buf;
    BinaryUtils::append<uint8_t>(buf, TYPE_TAG);
    BinaryUtils::append<uint64_t>(buf, getMemoryAddressId());
    BinaryUtils::append<uint8_t>(buf, turn_live_index_);
    BinaryUtils::append<uint8_t>(buf, river_live_index_);

    BinaryUtils::append<int>(buf, static_cast<int>(contested_pots_bb_.size()));
    for (const auto& pot : contested_pots_bb_) {
        BinaryUtils::append<int>(buf, static_cast<int>(pot.players.size()));
        for (int player_idx : pot.players) {
            BinaryUtils::append<int>(buf, player_idx);
        }
        BinaryUtils::append<double>(buf, pot.amount);
    }

    BinaryUtils::append<int>(buf, static_cast<int>(negative_bets_bb_.size()));
    for (double neg_bet : negative_bets_bb_) {
        const double bet = -neg_bet;
        BinaryUtils::append<double>(buf, bet);
    }

    return buf;
}

MixedCardsDeserializeData TerminalNodeEquity::deserialize(
    const vector<byte>& bytes,
    shared_ptr<CardsData> cards_data
) {
    size_t idx = 0;
    uint8_t tag = BinaryUtils::read<uint8_t>(bytes, idx);
    if (tag != TYPE_TAG) {
        throw logic_error("Invalid type tag for TerminalNodeEquity: " + to_string(tag));
    }
    uint64_t original_id = BinaryUtils::read<uint64_t>(bytes, idx);
    uint8_t turn_live = BinaryUtils::read<uint8_t>(bytes, idx);
    uint8_t river_live = BinaryUtils::read<uint8_t>(bytes, idx);

    int num_pots = BinaryUtils::read<int>(bytes, idx);
    vector<Pot<double>> contested_pots_bb;
    for (int i = 0; i < num_pots; i++) {
        int num_players = BinaryUtils::read<int>(bytes, idx);
        vector<int> players;
        for (int j = 0; j < num_players; j++) {
            players.push_back(BinaryUtils::read<int>(bytes, idx));
        }
        double amount_bb = BinaryUtils::read<double>(bytes, idx);
        contested_pots_bb.emplace_back(players, amount_bb);
    }

    int num_bets = BinaryUtils::read<int>(bytes, idx);
    vector<double> player_bets_bb;
    for (int i = 0; i < num_bets; i++) {
        player_bets_bb.push_back(BinaryUtils::read<double>(bytes, idx));
    }

    if (!cards_data) {
        throw logic_error("TerminalNodeEquity::deserialize requires non-null cards_data");
    }
    auto node = make_shared<TerminalNodeEquity>(
        contested_pots_bb,
        player_bets_bb,
        std::move(cards_data),
        turn_live,
        river_live
    );
    return MixedCardsDeserializeData{original_id, node, {}, {}};
}

}  // namespace mixed_cards
