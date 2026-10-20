#include "hand_data/stage.h"
#include "round_view/action_history.h"
#include "solver/round_cards/cards_data_interface.h"
#include "solver/round_cards/hand_range.h"
#include "solver/straregy_key/action_history_key.h"
#include "solver/straregy_key/action_key_registry.h"
#include "solver/straregy_key/cards_cluster_key.h"
#include "solver/straregy_key/cards_key_registry.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace std;

namespace {

ActionHistoryKey keyFor(int preflop_action, int flop_action) {
    RoundActions history;
    history[PREFLOP] = {preflop_action};
    history[FLOP] = {flop_action};
    return ActionHistoryKey::fromRoundActions(history);
}

// Distinct hands get distinct keys at every stage, the board only sets the key length
class HandClusterKeyMap : public ICardsClusterKeyMap {
public:
    CardsClusterKey getClusterCardsKey(
        const Hand& hand, span<const uint8_t> community_cards
    ) const override {
        size_t n_clusters = community_cards.empty()
            ? 1
            : size_t(stageFromNCommunityCards(int(community_cards.size()))) + 1;
        uint32_t hand_cluster = uint32_t(hand.data()[0]) * 52 + uint32_t(hand.data()[1]);
        vector<uint32_t> clusters(n_clusters, hand_cluster);
        return CardsClusterKey(clusters);
    }
};

// player 0 has a range, player 1 is dead, player 2 has a range
vector<optional<HandRange>> threeSeatRanges() {
    vector<optional<HandRange>> ranges(3);
    HandRange p0;
    p0.setWeight(uint8_t(0), uint8_t(1), 1.0);
    p0.setWeight(uint8_t(4), uint8_t(5), 1.0);
    p0.setWeight(uint8_t(8), uint8_t(9), 1.0);
    HandRange p2;
    p2.setWeight(uint8_t(2), uint8_t(3), 1.0);
    p2.setWeight(uint8_t(6), uint8_t(7), 1.0);
    ranges[0] = std::move(p0);
    ranges[2] = std::move(p2);
    return ranges;
}

// a scratch file removed at scope exit
struct TempFile {
    filesystem::path path;
    explicit TempFile(const char* name)
        : path(filesystem::temp_directory_path() / name) {
        filesystem::remove(path);
    }
    ~TempFile() { filesystem::remove(path); }

    string readAll() const {
        ifstream in(path, ios::binary);
        ostringstream buf;
        buf << in.rdbuf();
        return buf.str();
    }
    void writeAll(const string& bytes) const {
        ofstream out(path, ios::binary | ios::trunc);
        out.write(bytes.data(), streamsize(bytes.size()));
    }
};

}  // namespace

TEST(ActionKeyRegistrySerializationTest, RoundTripPreservesIdsAndMetadata) {
    ActionKeyRegistry registry;
    uint32_t id_a = registry.getOrAddActionKeyId(keyFor(100, -1), 3, FLOP, 0);
    uint32_t id_b = registry.getOrAddActionKeyId(keyFor(100, 200), 2, TURN, 1);
    uint32_t id_c = registry.getOrAddActionKeyId(keyFor(300, -1), 4, FLOP, 1);
    ASSERT_EQ(id_a, 0u);
    ASSERT_EQ(id_b, 1u);
    ASSERT_EQ(id_c, 2u);

    TempFile file("test_action_key_registry_roundtrip.bin");
    registry.serialize(file.path);
    string payload = file.readAll();
    ActionKeyRegistry loaded = ActionKeyRegistry::deserialize(file.path);

    EXPECT_TRUE(loaded == registry);
    ASSERT_EQ(loaded.size(), 3u);
    EXPECT_EQ(loaded.getActionKeyId(keyFor(100, 200)), id_b);
    EXPECT_EQ(loaded.getNChildren(id_b), 2u);
    EXPECT_EQ(loaded.getCurrentStage(id_b), TURN);
    EXPECT_EQ(loaded.getCurrentPlayer(id_b), 1);
    EXPECT_EQ(loaded.getActionHistoryKey(id_c), keyFor(300, -1));

    // the payload is a pure function of the id-ordered content
    loaded.serialize(file.path);
    EXPECT_EQ(file.readAll(), payload);
}

TEST(ActionKeyRegistrySerializationTest, EmptyRegistryRoundTrips) {
    ActionKeyRegistry registry;
    TempFile file("test_action_key_registry_empty.bin");
    registry.serialize(file.path);
    ActionKeyRegistry loaded = ActionKeyRegistry::deserialize(file.path);
    EXPECT_EQ(loaded.size(), 0u);
    EXPECT_TRUE(loaded == registry);
}

TEST(ActionKeyRegistrySerializationTest, RejectsMissingFileBadMagicTrailingBytesAndTruncation) {
    ActionKeyRegistry registry;
    registry.getOrAddActionKeyId(keyFor(100, -1), 3, FLOP, 0);

    TempFile file("test_action_key_registry_bad.bin");
    EXPECT_THROW(ActionKeyRegistry::deserialize(file.path), runtime_error);

    registry.serialize(file.path);
    string payload = file.readAll();

    string bad_magic = payload;
    bad_magic[0] = 'x';
    file.writeAll(bad_magic);
    EXPECT_THROW(ActionKeyRegistry::deserialize(file.path), runtime_error);

    file.writeAll(payload + '\0');
    EXPECT_THROW(ActionKeyRegistry::deserialize(file.path), runtime_error);

    file.writeAll(payload.substr(0, payload.size() - 4));
    EXPECT_THROW(ActionKeyRegistry::deserialize(file.path), exception);
}

TEST(CardsKeyRegistrySerializationTest, RoundTripPreservesIdsAcrossPlayersAndStages) {
    auto map = make_shared<HandClusterKeyMap>();
    vector<uint8_t> flop = {10, 11, 12};
    CardsKeyRegistry registry = CardsKeyRegistry::buildRegistry(threeSeatRanges(), map, flop);

    ASSERT_EQ(registry.numPlayers(), 3u);
    ASSERT_TRUE(registry.hasPlayer(0));
    ASSERT_FALSE(registry.hasPlayer(1));
    ASSERT_TRUE(registry.hasPlayer(2));
    // preflop is below the fixed flop, so it has no keys
    ASSERT_EQ(registry.size(PREFLOP, 0), 0u);
    ASSERT_EQ(registry.size(FLOP, 0), 3u);
    ASSERT_EQ(registry.size(RIVER, 2), 2u);

    TempFile file("test_cards_key_registry_roundtrip.bin");
    registry.serialize(file.path);
    string payload = file.readAll();
    CardsKeyRegistry loaded = CardsKeyRegistry::deserialize(file.path, map);

    EXPECT_TRUE(loaded == registry);
    EXPECT_EQ(loaded.numPlayers(), 3u);
    EXPECT_FALSE(loaded.hasPlayer(1));
    for (Stage s = FLOP; s <= RIVER; s = Stage(s + 1)) {
        for (int player : {0, 2}) {
            ASSERT_EQ(loaded.size(s, player), registry.size(s, player));
            for (uint32_t id = 0; id < registry.size(s, player); ++id) {
                const CardsClusterKey& key = registry.getCardsClusterKey(s, player, id);
                EXPECT_EQ(loaded.getCardsClusterKey(s, player, id), key);
                EXPECT_EQ(loaded.getCardsKeyId(s, player, key), id);
            }
        }
    }

    // the loaded registry resolves cards through the supplied map exactly as the original
    Hand hand(uint8_t(4), uint8_t(5));
    vector<uint8_t> board = {10, 11, 12, 20, 30};
    EXPECT_EQ(
        loaded.getCardsKeyIds(hand, board, 0, FLOP, RIVER),
        registry.getCardsKeyIds(hand, board, 0, FLOP, RIVER)
    );

    loaded.serialize(file.path);
    EXPECT_EQ(file.readAll(), payload);
}

TEST(CardsKeyRegistrySerializationTest, RejectsMissingFileBadMagicTrailingBytesAndTruncation) {
    auto map = make_shared<HandClusterKeyMap>();
    vector<uint8_t> flop = {10, 11, 12};
    CardsKeyRegistry registry = CardsKeyRegistry::buildRegistry(threeSeatRanges(), map, flop);

    TempFile file("test_cards_key_registry_bad.bin");
    EXPECT_THROW(CardsKeyRegistry::deserialize(file.path, map), runtime_error);

    registry.serialize(file.path);
    string payload = file.readAll();

    string bad_magic = payload;
    bad_magic[0] = 'x';
    file.writeAll(bad_magic);
    EXPECT_THROW(CardsKeyRegistry::deserialize(file.path, map), runtime_error);

    file.writeAll(payload + '\0');
    EXPECT_THROW(CardsKeyRegistry::deserialize(file.path, map), runtime_error);

    file.writeAll(payload.substr(0, payload.size() - 8));
    EXPECT_THROW(CardsKeyRegistry::deserialize(file.path, map), exception);
}
