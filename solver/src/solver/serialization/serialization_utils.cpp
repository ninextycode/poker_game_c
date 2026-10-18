#include "solver/serialization/serialization_utils.h"
#include "abstract/regret_data/regret_data.h"
#include "solver/serialization/binary_utils.h"

#include <cstddef>
#include <cstdint>
#include <fstream>
#include <limits>
#include <queue>
#include <stdexcept>
#include <unordered_map>
#include <utility>
#include <vector>

using namespace std;

namespace {

constexpr array<char, 8> kMixedTreeFileMagic = {'M', 'C', 'X', 'M', 'I', 'X', 'E', '8'};
constexpr array<char, 8> kHollowTreeFileMagic = {'H', 'O', 'L', 'L', 'O', 'W', 'T', '3'};

}  // namespace

vector<byte> SerializationUtils::serializeStrategyMetaPayload(const StrategyKeyMeta& meta) {
    vector<byte> out;
    BinaryUtils::append<uint32_t>(out, 0u);
    BinaryUtils::appendVec(out, meta.available_actions);
    BinaryUtils::append<uint64_t>(out, static_cast<uint64_t>(meta.visit_count));
    return out;
}

StrategyKeyMeta SerializationUtils::deserializeStrategyMetaPayload(const vector<byte>& buf) {
    size_t idx = 0;
    const uint32_t is_len = BinaryUtils::read<uint32_t>(buf, idx);
    if (idx + is_len > buf.size()) {
        throw invalid_argument("serialization_utils: deserialize StrategyMeta: truncated info_set bytes");
    }
    idx += is_len;
    vector<int> actions = BinaryUtils::readVec<int>(buf, idx);
    const uint64_t visits = BinaryUtils::read<uint64_t>(buf, idx);
    if (idx != buf.size()) {
        throw invalid_argument("serialization_utils: deserialize StrategyMeta: trailing bytes");
    }
    StrategyKeyMeta meta(std::move(actions));
    meta.visit_count = static_cast<size_t>(visits);
    return meta;
}

vector<byte> SerializationUtils::serializeRegretData(const RegretData& regret) {
    const vector<double>& regret_sum = regret.getRegretSum();
    const vector<double>& cum = regret.getCumulativeStrategyNotNorm();
    if (regret_sum.size() != cum.size()) {
        throw invalid_argument(
            "serializeRegretData: regret_sum and cumulative_strategy_not_norm size mismatch"
        );
    }
    vector<byte> out;
    BinaryUtils::appendVec(out, regret_sum);
    BinaryUtils::appendVec(out, cum);
    return out;
}

RegretData SerializationUtils::deserializeRegretData(const vector<byte>& bytes) {
    size_t idx = 0;
    vector<double> regret_sum = BinaryUtils::readVec<double>(bytes, idx);
    vector<double> cum = BinaryUtils::readVec<double>(bytes, idx);
    if (idx != bytes.size()) {
        throw invalid_argument("deserializeRegretData: trailing bytes");
    }
    if (regret_sum.size() != cum.size()) {
        throw invalid_argument(
            "deserializeRegretData: regret_sum and cumulative_strategy_not_norm length mismatch"
        );
    }
    return RegretData(std::move(regret_sum), std::move(cum));
}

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
    vector<byte> buf = node.serialize();

    uint32_t buf_size = buf.size();
    out.write(reinterpret_cast<const char*>(&buf_size), sizeof(buf_size));
    out.write(reinterpret_cast<const char*>(buf.data()), buf_size);
}

uint64_t SerializationUtils::writeTreeToFile(
    const string& path,
    const GameHeader& header,
    shared_ptr<const HollowRoundNode> root
) {
    return writeTreeToFile(
        path,
        header.n_players,
        header.starting_stack_bb,
        header.bet_size_rules,
        root
    );
}

uint64_t SerializationUtils::writeTreeToFile(
    const string& path,
    int n_players, int starting_stack_bb,
    const ActionIdAsChipsMapper::BetSizeRules& bet_size_rules,
    shared_ptr<const HollowRoundNode> root
) {
    ofstream out(path, ios::binary);
    if (!out) {
        throw runtime_error("Cannot open file for writing: " + path);
    }

    BinaryUtils::writeMagic8(out, kHollowTreeFileMagic);

    out.write(reinterpret_cast<const char*>(&n_players), sizeof(n_players));
    out.write(reinterpret_cast<const char*>(&starting_stack_bb), sizeof(starting_stack_bb));
    SerializationUtils::writeRulesToStream(out, bet_size_rules);

    uint64_t num_nodes = 0;

    if (!root) {
        out.write(reinterpret_cast<const char*>(&num_nodes), sizeof(num_nodes));
        return 0;
    }

    auto count_pos = out.tellp();
    out.write(reinterpret_cast<const char*>(&num_nodes), sizeof(num_nodes));

    queue<shared_ptr<const HollowRoundNode>> node_queue;
    node_queue.push(root);

    while (!node_queue.empty()) {
        auto node = node_queue.front();
        node_queue.pop();
        ++num_nodes;

        SerializationUtils::writeNodeToStream(out, *node);

        if (!node->isTerminal()) {
            shared_ptr<const HollowActionNode> action = 
                static_pointer_cast<const HollowActionNode>(node);
            for (auto& child : action->getChildren()) {
                node_queue.push(child);
            }
        }
    }

    out.seekp(count_pos);
    out.write(reinterpret_cast<const char*>(&num_nodes), sizeof(num_nodes));
    return num_nodes;
}

GameHeader SerializationUtils::readGameHeader(const string& path) {
    ifstream in(path, ios::binary);
    if (!in) {
        throw runtime_error("Cannot open file for reading: " + path);
    }

    BinaryUtils::readExpectMagic8(in, kHollowTreeFileMagic, "hollow tree file: bad magic (expected HOLLOWT3)");

    int n_players = 0;
    in.read(reinterpret_cast<char*>(&n_players), sizeof(n_players));

    int starting_stack_bb = 0;
    in.read(reinterpret_cast<char*>(&starting_stack_bb), sizeof(starting_stack_bb));

    ActionIdAsChipsMapper::BetSizeRules bet_size_rules = SerializationUtils::readRulesFromStream(in);

    return GameHeader{n_players, starting_stack_bb, std::move(bet_size_rules)};
}

GameTreeData SerializationUtils::readTreeFromFile(
    const string& path,
    shared_ptr<ClusterCardsKeyStore> cards_key_store,
    shared_ptr<PlayerEquityStore> player_equity_store
) {

    ifstream in(path, ios::binary);
    if (!in) {
        throw runtime_error("Cannot open file for reading: " + path);
    }

    BinaryUtils::readExpectMagic8(in, kHollowTreeFileMagic, "hollow tree file: bad magic (expected HOLLOWT3)");

    int n_players = 0;
    in.read(reinterpret_cast<char*>(&n_players), sizeof(n_players));

    int starting_stack_bb = 0;
    in.read(reinterpret_cast<char*>(&starting_stack_bb), sizeof(starting_stack_bb));

    auto bet_size_rules = SerializationUtils::readRulesFromStream(in);

    uint64_t num_nodes = 0;
    in.read(reinterpret_cast<char*>(&num_nodes), sizeof(num_nodes));

    unordered_map<uint64_t, DeserializeData> nodes;
    uint64_t root_id = 0;

    for (uint64_t i = 0; i < num_nodes; i++) {
        DeserializeData data = SerializationUtils::readNodeFromStream(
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
    shared_ptr<HollowRoundNode> root = nodes.at(root_id).node_;

    validateHollowTree(static_cast<const HollowActionNode&>(*root));
    
    return GameTreeData{n_players, starting_stack_bb, bet_size_rules, std::move(root)};
}

uint64_t SerializationUtils::writeMixedNodesTreeToFile(
    const string& path,
    int n_players,
    int starting_stack_bb,
    const ActionIdAsChipsMapper::BetSizeRules& bet_size_rules,
    shared_ptr<mixed_cards::MixedCardsRoundNode> root
) {
    ofstream out(path, ios::binary | ios::trunc);
    if (!out) {
        throw runtime_error("Cannot open mixed_cards tree file for writing: " + path);
    }

    BinaryUtils::writeMagic8(out, kMixedTreeFileMagic);

    out.write(reinterpret_cast<const char*>(&n_players), sizeof(n_players));
    out.write(reinterpret_cast<const char*>(&starting_stack_bb), sizeof(starting_stack_bb));
    SerializationUtils::writeRulesToStream(out, bet_size_rules);

    uint64_t num_nodes = 0;

    if (!root) {
        out.write(reinterpret_cast<const char*>(&num_nodes), sizeof(num_nodes));
        return 0;
    }

    const auto count_pos = out.tellp();
    out.write(reinterpret_cast<const char*>(&num_nodes), sizeof(num_nodes));

    queue<shared_ptr<mixed_cards::MixedCardsRoundNode>> q;
    q.push(root);

    while (!q.empty()) {
        const auto node = q.front();
        q.pop();
        ++num_nodes;

        vector<byte> buf = node->serialize();
        if (buf.size() > static_cast<size_t>(numeric_limits<uint32_t>::max())) {
            throw length_error("writeMixedNodesTreeToFile: serialized node exceeds uint32_t max length");
        }
        const uint32_t buf_size = static_cast<uint32_t>(buf.size());
        out.write(reinterpret_cast<const char*>(&buf_size), sizeof(buf_size));
        out.write(reinterpret_cast<const char*>(buf.data()), buf_size);

        if (node->hasChildren()) {
            shared_ptr<mixed_cards::NodeWithChildren> node_with_children =
                static_pointer_cast<mixed_cards::NodeWithChildren>(node);
            for (const auto& child : node_with_children->getChildren()) {
                q.push(child);
            }
        }
    }

    out.seekp(count_pos);
    out.write(reinterpret_cast<const char*>(&num_nodes), sizeof(num_nodes));
    return num_nodes;
}

MixedCardsGameTreeData SerializationUtils::readMixedNodesTreeFromFile(const string& path) {
    ifstream in(path, ios::binary);
    if (!in) {
        throw runtime_error("Cannot open mixed_cards tree file for reading: " + path);
    }

    BinaryUtils::readExpectMagic8(in, kMixedTreeFileMagic, "mixed_cards tree file: bad magic (expected MCXMIXE8)");

    int n_players = 0;
    in.read(reinterpret_cast<char*>(&n_players), sizeof(n_players));

    int starting_stack_bb = 0;
    in.read(reinterpret_cast<char*>(&starting_stack_bb), sizeof(starting_stack_bb));

    ActionIdAsChipsMapper::BetSizeRules bet_size_rules = SerializationUtils::readRulesFromStream(in);

    uint64_t num_nodes = 0;
    in.read(reinterpret_cast<char*>(&num_nodes), sizeof(num_nodes));

    if (num_nodes == 0) {
        return MixedCardsGameTreeData{
            GameHeader{n_players, starting_stack_bb, std::move(bet_size_rules)},
            nullptr
        };
    }

    unordered_map<uint64_t, mixed_cards::MixedCardsDeserializeData> nodes;
    uint64_t root_id = 0;

    for (uint64_t i = 0; i < num_nodes; ++i) {
        uint32_t buf_size = 0;
        in.read(reinterpret_cast<char*>(&buf_size), sizeof(buf_size));

        vector<byte> buf(buf_size);
        in.read(reinterpret_cast<char*>(buf.data()), buf_size);

        mixed_cards::MixedCardsDeserializeData data =
            mixed_cards::MixedCardsRoundNode::deserialize(buf);

        if (i == 0) {
            root_id = data.original_id_;
        }
        nodes[data.original_id_] = std::move(data);
    }

    mixed_cards::MixedCardsDeserializeData::mergeChildren(nodes);
    return MixedCardsGameTreeData{
        GameHeader{n_players, starting_stack_bb, std::move(bet_size_rules)},
        nodes.at(root_id).node_
    };
}
