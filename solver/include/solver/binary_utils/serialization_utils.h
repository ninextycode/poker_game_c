#pragma once

#include "solver/mccfr/cfr_data.h"
#include "solver/hollow_node/hollow_round_node.h"
#include "solver/mixed_cards_node/mixed_cards_round_node.h"
#include "solver/binary_utils/game_header.h"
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



struct MixedCardsGameTreeData {
    GameHeader game_header;
    shared_ptr<mixed_cards::MixedCardsRoundNode> root;
};

class SerializationUtils {
public:
    static vector<byte> serializeRegretData(const RegretData& regret);
    static RegretData deserializeRegretData(const vector<byte>& bytes);

    static vector<byte> serializeInfoSetMetaPayload(const StrategyKeyMeta& meta);
    static StrategyKeyMeta deserializeInfoSetMetaPayload(const vector<byte>& buf);

    template <SerializableInfoSetKey IS>
    static void serializeStrategyMetaMap(const StrategyMetaMap<IS>& infoset_meta, ofstream& out);

    template <SerializableInfoSetKey IS>
    static StrategyMetaMap<IS> deserializeStrategyMetaMap(ifstream& in);

    template <SerializableInfoSetKey IS>
    static void serializeStrategyRegretMap(
        const StrategyRegretMap<IS>& regret_data, ofstream& out
    );

    template <SerializableInfoSetKey IS>
    static StrategyRegretMap<IS> deserializeStrategyRegretMap(ifstream& in);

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

    static uint64_t writeMixedNodesTreeToFile(
        const string& path,
        int n_players,
        int starting_stack_bb,
        const ActionIdAsChipsMapper::BetSizeRules& bet_size_rules,
        const shared_ptr<mixed_cards::MixedCardsRoundNode>& root = nullptr
    );

    static MixedCardsGameTreeData readMixedNodesTreeFromFile(
        const string& path,
        shared_ptr<mixed_cards::CardsData> cards_data
    );
};

#include "solver/binary_utils/serialization_utils.hpp"
