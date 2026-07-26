#include "solver/minimal_node/minimal_round_node.h"

#include "solver/serialization/binary_utils.h"
#include <algorithm>
#include <ranges>
#include <stdexcept>
#include <unordered_map>

namespace {

MinimalDeserializeData deserializeTerminalPayload(const vector<byte>& bytes, size_t& idx, uint64_t original_id) {
    int n = BinaryUtils::read<int>(bytes, idx);
    vector<double> utilities(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
        utilities[static_cast<size_t>(i)] = BinaryUtils::read<double>(bytes, idx);
    }
    auto node = make_shared<MinimalTerminalNode>(std::move(utilities));
    return MinimalDeserializeData{original_id, node, {}, {}};
}

} // namespace

MinimalDeserializeData MinimalRoundNode::deserialize(const vector<byte>& buf) {
    uint8_t type_tag = static_cast<uint8_t>(buf[0]);
    if (type_tag == MinimalActionNode::TYPE_TAG) {
        return MinimalActionNode::deserialize(buf);
    }
    if (type_tag == MinimalTerminalNode::TYPE_TAG || type_tag == MinimalTerminalNode::LEGACY_TYPE_TAG_FOLD) {
        return MinimalTerminalNode::deserialize(buf);
    }
    if (type_tag == MinimalChanceNode::TYPE_TAG) {
        return MinimalChanceNode::deserialize(buf);
    }
    if (type_tag == MSkipHandDealNode::TYPE_TAG) {
        return MSkipHandDealNode::deserialize(buf);
    }
    throw logic_error("Invalid type tag for MinimalRoundNode: " + to_string(type_tag));
}

MinimalActionNode::MinimalActionNode(
    RoundInfoSet info_set,
    const vector<int>& children_actions,
    const vector<shared_ptr<MinimalRoundNode>>& children
)
    : info_set_(std::move(info_set)),
      children_actions_(),
      children_() {
    setChildren(children_actions, children);
}

void MinimalActionNode::setChildren(
    const vector<int>& children_actions,
    const vector<shared_ptr<MinimalRoundNode>>& children
) {
    if (children_actions.size() != children.size()) {
        throw logic_error("Children actions and children must have the same size");
    }
    for (size_t i = 0; i < children_actions.size(); i++) {
        addChild(children_actions[i], children[i]);
    }
}

void MinimalActionNode::addChild(int action, shared_ptr<MinimalRoundNode> child) {
    if (ranges::contains(children_, child)) {
        throw logic_error("Child with action " + to_string(action) + " already exists");
    }
    children_actions_.push_back(action);
    children_.push_back(std::move(child));
}

const vector<shared_ptr<MinimalRoundNode>>& MinimalActionNode::getChildren() const {
    return children_;
}

const vector<int>& MinimalActionNode::getChildrenActions() const {
    return children_actions_;
}

shared_ptr<MinimalRoundNode> MinimalActionNode::getChildByAction(int action) const {
    auto it = ranges::find(children_actions_, action);
    if (it != children_actions_.end()) {
        auto idx = distance(children_actions_.begin(), it);
        return children_.at(static_cast<size_t>(idx));
    }
    throw std::out_of_range("Action not found in children_actions_");
}

shared_ptr<MinimalRoundNode> MinimalActionNode::getChildByIndex(size_t idx) const {
    return children_.at(idx);
}

bool MinimalActionNode::operator==(const MinimalActionNode& other) const {
    if (info_set_.getCanonicalFormCardsRef() != other.info_set_.getCanonicalFormCardsRef()
        || info_set_.getActionHistory() != other.info_set_.getActionHistory()
        || children_actions_ != other.children_actions_
        || children_.size() != other.children_.size()) {
        return false;
    }
    for (size_t i = 0; i < children_.size(); ++i) {
        if (!MinimalRoundNode::minimalNodeEqual(*children_[i], *other.children_[i])) {
            return false;
        }
    }
    return true;
}

vector<byte> MinimalActionNode::serialize() const {
    vector<byte> buf;
    BinaryUtils::append<uint8_t>(buf, TYPE_TAG);
    BinaryUtils::append<uint64_t>(buf, getMemoryAddressId());
    const vector<byte> is_bytes = info_set_.toBytes();
    BinaryUtils::appendVec(buf, is_bytes);
    BinaryUtils::append<int>(buf, static_cast<int>(children_.size()));
    for (size_t i = 0; i < children_.size(); i++) {
        BinaryUtils::append<int>(buf, children_actions_[i]);
        BinaryUtils::append<uint64_t>(buf, children_[i]->getMemoryAddressId());
    }
    return buf;
}

MinimalDeserializeData MinimalActionNode::deserialize(const vector<byte>& bytes) {
    size_t idx = 0;
    uint8_t tag = BinaryUtils::read<uint8_t>(bytes, idx);
    if (tag != TYPE_TAG) {
        throw logic_error("Invalid type tag for MinimalActionNode: " + to_string(tag));
    }
    uint64_t original_id = BinaryUtils::read<uint64_t>(bytes, idx);
    vector<byte> is_bytes = BinaryUtils::readVec<byte>(bytes, idx);
    RoundInfoSet info_set = RoundInfoSet::fromBytes(is_bytes);
    int num_children = BinaryUtils::read<int>(bytes, idx);
    vector<int> children_actions;
    vector<uint64_t> children_ids;
    children_actions.reserve(static_cast<size_t>(num_children));
    children_ids.reserve(static_cast<size_t>(num_children));
    for (int i = 0; i < num_children; i++) {
        children_actions.push_back(BinaryUtils::read<int>(bytes, idx));
        children_ids.push_back(BinaryUtils::read<uint64_t>(bytes, idx));
    }
    auto node = make_shared<MinimalActionNode>(std::move(info_set));
    return MinimalDeserializeData{original_id, node, std::move(children_actions), std::move(children_ids)};
}

MinimalChanceNode::MinimalChanceNode(
    vector<double> outcome_probabilities,
    const vector<int>& outcome_actions,
    const vector<shared_ptr<MinimalRoundNode>>& children
)
    : outcome_probabilities_(),
      outcome_actions_(),
      children_() {
    setOutcomes(std::move(outcome_probabilities), outcome_actions, children);
}

void MinimalChanceNode::setOutcomes(
    vector<double> outcome_probabilities,
    const vector<int>& outcome_actions,
    const vector<shared_ptr<MinimalRoundNode>>& children
) {
    if (
        outcome_probabilities.size() != outcome_actions.size()
        || outcome_actions.size() != children.size()
        || outcome_probabilities.size() != children.size()
    ) {
        throw logic_error("MinimalChanceNode: probabilities, actions, and children size mismatch");
    }
    outcome_probabilities_ = std::move(outcome_probabilities);
    outcome_actions_ = outcome_actions;
    children_.clear();
    children_.reserve(children.size());
    for (const auto& c : children) {
        children_.push_back(c);
    }
}

void MinimalChanceNode::addOutcome(int action, double probability, shared_ptr<MinimalRoundNode> child) {
    if (ranges::contains(children_, child)) {
        throw logic_error("MinimalChanceNode: duplicate child pointer");
    }
    outcome_actions_.push_back(action);
    outcome_probabilities_.push_back(probability);
    children_.push_back(std::move(child));
}

shared_ptr<MinimalRoundNode> MinimalChanceNode::getChildByAction(int action) const {
    auto it = ranges::find(outcome_actions_, action);
    if (it != outcome_actions_.end()) {
        auto i = static_cast<size_t>(distance(outcome_actions_.begin(), it));
        return children_.at(i);
    }
    throw std::out_of_range("Outcome action not found");
}

shared_ptr<MinimalRoundNode> MinimalChanceNode::getChildByIndex(size_t idx) const {
    return children_.at(idx);
}

bool MinimalChanceNode::operator==(const MinimalChanceNode& other) const {
    if (outcome_probabilities_ != other.outcome_probabilities_
        || outcome_actions_ != other.outcome_actions_
        || children_.size() != other.children_.size()) {
        return false;
    }
    for (size_t i = 0; i < children_.size(); ++i) {
        if (!MinimalRoundNode::minimalNodeEqual(*children_[i], *other.children_[i])) {
            return false;
        }
    }
    return true;
}

vector<byte> MinimalChanceNode::serialize() const {
    vector<byte> buf;
    BinaryUtils::append<uint8_t>(buf, TYPE_TAG);
    BinaryUtils::append<uint64_t>(buf, getMemoryAddressId());
    const int n = static_cast<int>(outcome_probabilities_.size());
    BinaryUtils::append<int>(buf, n);
    for (int i = 0; i < n; ++i) {
        BinaryUtils::append<double>(buf, outcome_probabilities_[static_cast<size_t>(i)]);
    }
    for (int i = 0; i < n; ++i) {
        BinaryUtils::append<int>(buf, outcome_actions_[static_cast<size_t>(i)]);
    }
    for (int i = 0; i < n; ++i) {
        BinaryUtils::append<uint64_t>(buf, children_[static_cast<size_t>(i)]->getMemoryAddressId());
    }
    return buf;
}

MinimalDeserializeData MinimalChanceNode::deserialize(const vector<byte>& bytes) {
    size_t idx = 0;
    uint8_t tag = BinaryUtils::read<uint8_t>(bytes, idx);
    if (tag != TYPE_TAG) {
        throw logic_error("Invalid type tag for MinimalChanceNode: " + to_string(tag));
    }
    uint64_t original_id = BinaryUtils::read<uint64_t>(bytes, idx);
    int n = BinaryUtils::read<int>(bytes, idx);
    vector<double> probs(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
        probs[static_cast<size_t>(i)] = BinaryUtils::read<double>(bytes, idx);
    }
    vector<int> actions(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
        actions[static_cast<size_t>(i)] = BinaryUtils::read<int>(bytes, idx);
    }
    vector<uint64_t> child_ids(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
        child_ids[static_cast<size_t>(i)] = BinaryUtils::read<uint64_t>(bytes, idx);
    }
    vector<shared_ptr<MinimalRoundNode>> placeholders(static_cast<size_t>(n));
    auto node = make_shared<MinimalChanceNode>(std::move(probs), actions, placeholders);
    return MinimalDeserializeData{original_id, node, std::move(actions), std::move(child_ids)};
}

void MinimalChanceNode::setChildAtIndexForDeserialize(size_t index, shared_ptr<MinimalRoundNode> child) {
    if (index >= children_.size()) {
        throw std::out_of_range("MinimalChanceNode::setChildAtIndexForDeserialize");
    }
    if (children_[index] != nullptr) {
        throw logic_error("MinimalChanceNode: duplicate merge at index");
    }
    children_[index] = std::move(child);
}

void MinimalDeserializeData::mergeChildren(unordered_map<uint64_t, MinimalDeserializeData>& nodes) {
    for (auto& [id, data] : nodes) {
        for (size_t i = 0; i < data.children_ids_.size(); i++) {
            uint64_t child_id = data.children_ids_[i];
            int action = data.children_actions_[i];
            auto it = nodes.find(child_id);
            if (it == nodes.end()) {
                throw logic_error("Child with id " + to_string(child_id) + " not found");
            }
            if (auto* action_node = dynamic_cast<MinimalActionNode*>(data.node_.get())) {
                action_node->addChild(action, it->second.node_);
            } else if (auto* chance_node = dynamic_cast<MinimalChanceNode*>(data.node_.get())) {
                (void)action;
                chance_node->setChildAtIndexForDeserialize(i, it->second.node_);
            } else if (auto* skip_node = dynamic_cast<MSkipHandDealNode*>(data.node_.get())) {
                (void)action;
                (void)i;
                skip_node->setChildForDeserialize(it->second.node_);
            } else {
                throw logic_error("Node with id " + to_string(id) + " is not a branching node");
            }
        }
    }
}

MinimalTerminalNode::MinimalTerminalNode(vector<double> utilities_bb)
    : utilities_bb_(std::move(utilities_bb)) {}

bool MinimalTerminalNode::operator==(const MinimalTerminalNode& other) const {
    return utilities_bb_ == other.utilities_bb_;
}

vector<byte> MinimalTerminalNode::serialize() const {
    vector<byte> buf;
    BinaryUtils::append<uint8_t>(buf, TYPE_TAG);
    BinaryUtils::append<uint64_t>(buf, getMemoryAddressId());
    BinaryUtils::append<int>(buf, static_cast<int>(utilities_bb_.size()));
    for (double x : utilities_bb_) {
        BinaryUtils::append<double>(buf, x);
    }
    return buf;
}

MinimalDeserializeData MinimalTerminalNode::deserialize(const vector<byte>& bytes) {
    size_t idx = 0;
    uint8_t tag = BinaryUtils::read<uint8_t>(bytes, idx);
    if (tag != MinimalTerminalNode::TYPE_TAG && tag != MinimalTerminalNode::LEGACY_TYPE_TAG_FOLD) {
        throw logic_error("Invalid type tag for MinimalTerminalNode: " + to_string(tag));
    }
    uint64_t original_id = BinaryUtils::read<uint64_t>(bytes, idx);
    return deserializeTerminalPayload(bytes, idx, original_id);
}

MSkipHandDealNode::MSkipHandDealNode(shared_ptr<MinimalRoundNode> child)
    : child_(std::move(child)) {
}

void MSkipHandDealNode::setChildForDeserialize(shared_ptr<MinimalRoundNode> child) {
    if (child_) {
        throw logic_error("MinimalSkipHandDealNode: child already merged");
    }
    child_ = std::move(child);
}

bool MSkipHandDealNode::operator==(const MSkipHandDealNode& other) const {
    if (!child_ || !other.child_) {
        return false;
    }
    return MinimalRoundNode::minimalNodeEqual(*child_, *other.child_);
}

vector<byte> MSkipHandDealNode::serialize() const {
    if (!child_) {
        throw logic_error("MinimalSkipHandDealNode::serialize: child not set");
    }
    vector<byte> buf;
    BinaryUtils::append<uint8_t>(buf, TYPE_TAG);
    BinaryUtils::append<uint64_t>(buf, getMemoryAddressId());
    BinaryUtils::append<uint64_t>(buf, child_->getMemoryAddressId());
    return buf;
}

MinimalDeserializeData MSkipHandDealNode::deserialize(const vector<byte>& bytes) {
    size_t idx = 0;
    uint8_t tag = BinaryUtils::read<uint8_t>(bytes, idx);
    if (tag != TYPE_TAG) {
        throw logic_error("Invalid type tag for MinimalSkipHandDealNode: " + to_string(tag));
    }
    uint64_t original_id = BinaryUtils::read<uint64_t>(bytes, idx);
    const uint64_t child_id = BinaryUtils::read<uint64_t>(bytes, idx);
    auto node = make_shared<MSkipHandDealNode>(nullptr);
    return MinimalDeserializeData{
        original_id,
        node,
        vector<int>{0},
        vector<uint64_t>{child_id}
    };
}

bool MinimalRoundNode::minimalNodeEqual(const MinimalRoundNode& a, const MinimalRoundNode& b) {
    if (a.getTypeTag() != b.getTypeTag()) {
        return false;
    }
    switch (a.getTypeTag()) {
    case MinimalActionNode::TYPE_TAG:
        return static_cast<const MinimalActionNode&>(a) == static_cast<const MinimalActionNode&>(b);
    case MinimalChanceNode::TYPE_TAG:
        return static_cast<const MinimalChanceNode&>(a) == static_cast<const MinimalChanceNode&>(b);
    case MSkipHandDealNode::TYPE_TAG:
        return static_cast<const MSkipHandDealNode&>(a)
            == static_cast<const MSkipHandDealNode&>(b);
    case MinimalTerminalNode::TYPE_TAG:
        return static_cast<const MinimalTerminalNode&>(a) == static_cast<const MinimalTerminalNode&>(b);
    default:
        return false;
    }
}
