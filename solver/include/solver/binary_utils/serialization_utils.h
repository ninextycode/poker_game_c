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

template <typename K>
concept SerializableKey = requires(const K& k, const vector<byte>& b) {
    { k.serialize() } -> same_as<vector<byte>>;
    { K::deserialize(b) } -> same_as<K>;
};



struct MixedCardsGameTreeData {
    GameHeader game_header;
    shared_ptr<mixed_cards::MixedCardsRoundNode> root;
};

class SerializationUtils {
public:
    static vector<byte> serializeRegretData(const RegretData& regret);
    static RegretData deserializeRegretData(const vector<byte>& bytes);
    
    static vector<byte> serializeStrategyMetaPayload(const StrategyKeyMeta& meta);
    static StrategyKeyMeta deserializeStrategyMetaPayload(const vector<byte>& buf);

    template <SerializableKey K>
    static void serializeStrategyMetaMap(const StrategyMetaMap<K>& strategy_meta, ofstream& out);

    template <SerializableKey K>
    static StrategyMetaMap<K> deserializeStrategyMetaMap(ifstream& in);

    template <SerializableKey K>
    static void serializeStrategyRegretMap(
        const StrategyRegretMap<K>& regret_data, ofstream& out
    );

    template <SerializableKey K>
    static StrategyRegretMap<K> deserializeStrategyRegretMap(ifstream& in);

    template <SerializableKey K>
    static CumulativeStrategyMap<K> deserializeCumulativeStrategyMap(ifstream& in);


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
