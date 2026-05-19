#include "solver/mixed_cards_node/mixed_cards_round_node.h"
#include "solver/mixed_cards_node/mixed_nodes_utils.h"
#include "solver/serialization/binary_utils.h"
#include <algorithm>
#include <iterator>
#include <ranges>
#include <stdexcept>
#include <unordered_map>

namespace mixed_cards {

// --- MixedCardsRoundNode ---------------------------------------------------------------------

MixedCardsDeserializeData MixedCardsRoundNode::deserialize(const vector<byte>& buf) {
    uint8_t type_tag = static_cast<uint8_t>(buf[0]);
    if (type_tag == DecisionNode::TYPE_TAG) {
        return DecisionNode::deserialize(buf);
    }
    if (type_tag == ChanceNode::TYPE_TAG) {
        return ChanceNode::deserialize(buf);
    }
    if (type_tag == TerminalNodeEquity::TYPE_TAG) {
        return TerminalNodeEquity::deserialize(buf);
    }
    if (type_tag == TerminalNodeFold::TYPE_TAG) {
        return TerminalNodeFold::deserialize(buf);
    }
    throw logic_error("Invalid type tag for MixedCardsRoundNode: " + to_string(type_tag));
}

// --- MixedCardsDeserializeData ---------------------------------------------------------------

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

// --- NodeWithChildren ------------------------------------------------------------------------

const vector<shared_ptr<MixedCardsRoundNode>>& NodeWithChildren::getChildren() const {
    return children_;
}

const vector<int>& NodeWithChildren::getLegalActions() const {
    return actions_;
}

void NodeWithChildren::setChildren(
    vector<int> children_actions,
    vector<shared_ptr<MixedCardsRoundNode>> children
) {
    if (children_actions.size() != children.size()) {
        throw logic_error("NodeWithChildren: actions and children size mismatch");
    }
    actions_ = std::move(children_actions);
    children_ = std::move(children);
}

void NodeWithChildren::addChild(int action, shared_ptr<MixedCardsRoundNode> child) {
    if (ranges::contains(children_, child)) {
        throw logic_error("NodeWithChildren: duplicate child pointer");
    }
    actions_.push_back(action);
    children_.push_back(std::move(child));
}

shared_ptr<MixedCardsRoundNode> NodeWithChildren::getChildByAction(int action) const {
    auto it = ranges::find(actions_, action);
    if (it != actions_.end()) {
        auto i = static_cast<size_t>(distance(actions_.begin(), it));
        return children_.at(i);
    }
    throw out_of_range("NodeWithChildren: action not found");
}

shared_ptr<MixedCardsRoundNode> NodeWithChildren::getChildByIndex(size_t idx) const {
    return children_.at(idx);
}

uint64_t NodeWithChildren::childrenVectorsHeapBytes() const {
    uint64_t s = 0;
    s += static_cast<uint64_t>(actions_.capacity()) * sizeof(int);
    s += static_cast<uint64_t>(children_.capacity()) * sizeof(shared_ptr<MixedCardsRoundNode>);
    return s;
}

uint64_t NodeWithChildren::inMemorySizeWithChildren() const {
    uint64_t s = inMemorySizeNoChildren();
    for (const auto& ch : children_) {
        if (ch) {
            s += ch->inMemorySizeWithChildren();
        }
    }
    return s;
}

// --- DecisionNode ----------------------------------------------------------------------------

DecisionNode::DecisionNode(
    Stage stage,
    int player_index,
    RoundActions action_history,
    uint8_t turn_live_index,
    uint8_t river_live_index
) :
    stage_(stage),
    player_index_(player_index),
    action_history_(std::move(action_history)),
    turn_live_index_(turn_live_index),
    river_live_index_(river_live_index)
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

uint8_t DecisionNode::getTurnLiveIndex() const {
    return turn_live_index_;
}

uint8_t DecisionNode::getRiverLiveIndex() const {
    return river_live_index_;
}

vector<uint8_t> DecisionNode::getCommunityCards(const LiveCardsHelper& live_cards_helper) const {
    return live_cards_helper.getCommunityCards(turn_live_index_, river_live_index_);
}

uint64_t DecisionNode::inMemorySizeNoChildren() const {
    uint64_t s = sizeof(DecisionNode);
    s += MixedNodesUtils::roundActionsHeapBytes(action_history_);
    s += childrenVectorsHeapBytes();
    return s;
}

vector<byte> DecisionNode::serialize() const {
    vector<byte> buf;
    BinaryUtils::append<uint8_t>(buf, TYPE_TAG);
    BinaryUtils::append<uint64_t>(buf, getMemoryAddressId());
    BinaryUtils::append<uint8_t>(buf, static_cast<uint8_t>(stage_));
    BinaryUtils::append<int>(buf, player_index_);
    BinaryUtils::appendRoundActions(buf, action_history_);
    BinaryUtils::append<uint8_t>(buf, turn_live_index_);
    BinaryUtils::append<uint8_t>(buf, river_live_index_);

    BinaryUtils::append<int>(buf, static_cast<int>(children_.size()));
    for (size_t i = 0; i < children_.size(); i++) {
        BinaryUtils::append<int>(buf, actions_[i]);
        BinaryUtils::append<uint64_t>(buf, children_[i]->getMemoryAddressId());
    }
    return buf;
}

MixedCardsDeserializeData DecisionNode::deserialize(const vector<byte>& bytes) {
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

    auto node = make_shared<DecisionNode>(
        stage,
        player_index,
        std::move(action_history),
        turn_live,
        river_live
    );
    return MixedCardsDeserializeData{
        original_id,
        node,
        std::move(children_actions),
        std::move(children_ids)
    };
}

// --- ChanceNode --------------------------------------------------------------------------------

ChanceNode::ChanceNode(
    uint8_t turn_live_index
) :
    turn_live_index_(turn_live_index)
{
}

uint64_t ChanceNode::inMemorySizeNoChildren() const {
    return sizeof(ChanceNode) + childrenVectorsHeapBytes();
}

vector<byte> ChanceNode::serialize() const {
    vector<byte> buf;
    BinaryUtils::append<uint8_t>(buf, TYPE_TAG);
    BinaryUtils::append<uint64_t>(buf, getMemoryAddressId());
    BinaryUtils::append<uint8_t>(buf, turn_live_index_);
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
    uint8_t turn_live_index = BinaryUtils::read<uint8_t>(bytes, idx);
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
    auto node = make_shared<ChanceNode>(turn_live_index);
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


vector<uint8_t> ChanceNode::getChildrenCards(
    const LiveCardsHelper& live_cards_helper
) const {
    vector<uint8_t> children_cards;
    
    uint8_t turn_live_index = turn_live_index_;
    uint8_t river_live_index = Card::NOT_SET;
    bool actions_are_river = (turn_live_index_ != Card::NOT_SET);

    const vector<int>& legal_actions = getLegalActions();
    for (int live_index : legal_actions) {
        if (actions_are_river) {
            river_live_index = live_index;
        } else {
            turn_live_index = live_index;
        }
        uint8_t card = live_cards_helper.getCardByLiveIndex(
            turn_live_index, river_live_index
        );
        children_cards.push_back(card);
    }
    return children_cards;
}

vector<double> ChanceNode::getChildrenProbabilities(
    const LiveCardsHelper& live_cards_helper,
    const JointHandRange& range_info
) const {
    // convert each child to card
    array<double, 52> deck_probabilities = range_info.getDeckProbabilities();
    vector<double> children_probabilities;

    vector<uint8_t> children_cards = getChildrenCards(live_cards_helper);
    for (uint8_t card : children_cards) {
        double probability = deck_probabilities[card];
        children_probabilities.push_back(probability);
    }
    return children_probabilities;
}

vector<pair<uint8_t, double>> ChanceNode::getChildrenCardsProbs(
    const LiveCardsHelper& live_cards_helper,
    const JointHandRange& range_info
) const {
    vector<pair<uint8_t, double>> children_cards_probs;
    array<double, 52> deck_probabilities = range_info.getDeckProbabilities();
    vector<uint8_t> children_cards = getChildrenCards(live_cards_helper);

    for (size_t i = 0; i < children_cards.size(); ++i) {
        uint8_t card = children_cards[i];
        double probability = deck_probabilities[card];
        children_cards_probs.push_back(make_pair(card, probability));
    }
    return children_cards_probs;
}


// --- TerminalNodeFold ------------------------------------------------------------------------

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

TerminalNodeFold::TerminalNodeFold(
    vector<double> equity_bb
):
    TerminalNode(),
    equity_(std::move(equity_bb))
{
}

vector<double> TerminalNodeFold::getRoundEV() const {
    return equity_;
}

uint64_t TerminalNodeFold::inMemorySizeNoChildren() const {
    return sizeof(TerminalNodeFold)
        + static_cast<uint64_t>(equity_.capacity()) * sizeof(double);
}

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

// --- TerminalNodeEquity ----------------------------------------------------------------------

TerminalNodeEquity::TerminalNodeEquity(
    const vector<Pot<double>>& contested_pots_bb_raw,
    const vector<double>& player_bets_bb,
    uint8_t turn_live_index,
    uint8_t river_live_index
) :
    TerminalNode(),
    contested_pots_bb_(),
    negative_bets_bb_(player_bets_bb.size()),
    turn_live_index_(turn_live_index),
    river_live_index_(river_live_index)
{
    for (size_t i = 0; i < player_bets_bb.size(); ++i) {
        negative_bets_bb_[i] = -player_bets_bb[i];
    }

    for (const Pot<double>& pot : contested_pots_bb_raw) {
        if (pot.players.size() == 0) {
            throw logic_error("Pot has no players");
        } else if (pot.players.size() == 1) {
            // return back the uncalled bet    
            negative_bets_bb_[pot.players[0]] += pot.amount;
        } else {
            // add the pot to the list of contested pots
            contested_pots_bb_.push_back(pot);
        }
    }
}

vector<double> TerminalNodeEquity::getRoundEV(
    const vector<Hand>& seat_hands,
    const LiveCardsHelper& live_cards_helper,
    const IEquityMap& equity_map
) const {
    vector<double> round_ev = negative_bets_bb_;
    const vector<uint8_t> community =
        live_cards_helper.getCommunityCards(turn_live_index_, river_live_index_);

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

        vector<double> eq = equity_map.calculateEquity(hands, community);

        for (size_t i = 0; i < players.size(); ++i) {
            round_ev[players[i]] += eq[i] * pot.amount;
        }
    }

    return round_ev;
}

uint64_t TerminalNodeEquity::inMemorySizeNoChildren() const {
    uint64_t s = sizeof(TerminalNodeEquity);
    s += MixedNodesUtils::contestedPotsHeapBytes(contested_pots_bb_);
    s += static_cast<uint64_t>(negative_bets_bb_.capacity()) * sizeof(double);
    return s;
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

MixedCardsDeserializeData TerminalNodeEquity::deserialize(const vector<byte>& bytes) {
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
        contested_pots_bb.emplace_back(std::move(players), amount_bb);
    }

    int num_bets = BinaryUtils::read<int>(bytes, idx);
    vector<double> player_bets_bb;
    for (int i = 0; i < num_bets; i++) {
        player_bets_bb.push_back(BinaryUtils::read<double>(bytes, idx));
    }

    auto node = make_shared<TerminalNodeEquity>(
        std::move(contested_pots_bb),
        std::move(player_bets_bb),
        turn_live,
        river_live
    );
    return MixedCardsDeserializeData{original_id, node, {}, {}};
}

}  // namespace mixed_cards
