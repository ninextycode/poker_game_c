#pragma once

#include "solver/mccfr/cfr_data.h"
#include "solver/hollow_node/hollow_round_node.h"

#include <concepts>
#include <cstdint>
#include <fstream>
#include <string>
#include <vector>

using namespace std;

template <typename IS>
concept SerializableInfoSetKey = requires(const IS& k, const vector<byte>& b) {
    { k.serialize() } -> same_as<vector<byte>>;
    { IS::deserialize(b) } -> same_as<IS>;
};

/** Prefix of a serialized hollow tree file: players, stack, betting rules (no nodes). */
struct GameHeader {
    int n_players = 0;
    int starting_stack_bb = 0;
    ActionIdAsChipsMapper::BetSizeRules bet_size_rules;
};

class SerializationUtils {
public:
    static vector<byte> serializeRegretData(const RegretData& regret);
    static RegretData deserializeRegretData(const vector<byte>& bytes);

    static vector<byte> serializeInfoSetMetaPayload(const InfoSetMeta& meta);
    static InfoSetMeta deserializeInfoSetMetaPayload(const vector<byte>& buf);

    template <SerializableInfoSetKey IS>
    static void serializeInfoSetMetaMap(const InfoSetMetaMap<IS>& infoset_meta, ofstream& out);

    template <SerializableInfoSetKey IS>
    static InfoSetMetaMap<IS> deserializeInfoSetMetaMap(ifstream& in);

    template <SerializableInfoSetKey IS>
    static void serializeInfoSetRegretMap(const InfoSetRegretMap<IS>& regret_data, ofstream& out);

    template <SerializableInfoSetKey IS>
    static InfoSetRegretMap<IS> deserializeInfoSetRegretMap(ifstream& in);

    static uint64_t writeTreeToFile(
        const string& path,
        int n_players, int starting_stack_bb,
        const ActionIdAsChipsMapper::BetSizeRules& bet_size_rules,
        const shared_ptr<HollowRoundNode>& root = nullptr
    );

    static GameTreeData readTreeFromFile(const string& path);

    static GameHeader readGameHeader(const string& path);

    static void writeRulesToStream(ofstream& out, const ActionIdAsChipsMapper::BetSizeRules& rules);
    static ActionIdAsChipsMapper::BetSizeRules readRulesFromStream(ifstream& in);

    static void writeNodeToStream(ofstream& out, const HollowRoundNode& node);
    static DeserializeData readNodeFromStream(
        ifstream& in,
        shared_ptr<ClusterCardsKeyStore> cards_key_store,
        shared_ptr<PlayerEquityStore> player_equity_store
    );
};

#include "solver/binary_utils/serialization_utils.hpp"
