#include <gtest/gtest.h>

#include "solver/misc_utils/game_info.h"
#include "solver/exec/bet_rules.h"

#include "hand_data/card.h"
#include "hand_data/stage.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <optional>
#include <variant>

#include <nlohmann/json.hpp>

using namespace std;
using nlohmann::json;
namespace fs = filesystem;

namespace {

bool player_hand_slot_less(const PlayerHandSlot& a, const PlayerHandSlot& b) {
    return a.player_index < b.player_index;
}

void touch_file(const fs::path& p) {
    ofstream f(p, ios::binary);
    f.put('\0');
}

vector<int64_t> expand_starting_stacks_chips(const GameInfo& g) {
    if (holds_alternative<int64_t>(g.starting_stacks_chips)) {
        const int64_t v = get<int64_t>(g.starting_stacks_chips);
        return vector<int64_t>(static_cast<size_t>(g.num_players), v);
    }
    return get<vector<int64_t>>(g.starting_stacks_chips);
}

void expect_meta_equivalent(const GameInfo& a, const GameInfo& b) {
    EXPECT_EQ(a.num_players, b.num_players);
    EXPECT_EQ(a.small_blind_chips, b.small_blind_chips);
    EXPECT_EQ(a.big_blind_chips, b.big_blind_chips);
    EXPECT_EQ(expand_starting_stacks_chips(a), expand_starting_stacks_chips(b));
    EXPECT_EQ(a.flop_cards, b.flop_cards);
    EXPECT_EQ(a.turn_card, b.turn_card);
    EXPECT_EQ(a.river_card, b.river_card);
    EXPECT_EQ(a.voluntary_action_history, b.voluntary_action_history);

    error_code ec;
    EXPECT_EQ(
        fs::weakly_canonical(a.cluster_maps_path, ec),
        fs::weakly_canonical(b.cluster_maps_path, ec)
    );

    vector<PlayerHandSlot> sa = a.hand_data;
    vector<PlayerHandSlot> sb = b.hand_data;
    sort(sa.begin(), sa.end(), player_hand_slot_less);
    sort(sb.begin(), sb.end(), player_hand_slot_less);
    ASSERT_EQ(sa.size(), sb.size());
    for (size_t i = 0; i < sa.size(); ++i) {
        EXPECT_EQ(sa[i].player_index, sb[i].player_index) << "i=" << i;
        const PlayerHandEntry& va = sa[i].hand;
        const PlayerHandEntry& vb = sb[i].hand;
        ASSERT_EQ(va.index(), vb.index()) << "seat=" << sa[i].player_index;
        if (holds_alternative<PlayerHandRange>(va)) {
            const auto& ra = get<PlayerHandRange>(va);
            const auto& rb = get<PlayerHandRange>(vb);
            for (size_t k = 0; k < 1326; ++k) {
                EXPECT_DOUBLE_EQ(ra.range.getWeightByIndex(k), rb.range.getWeightByIndex(k))
                    << "seat=" << sa[i].player_index << " k=" << k;
            }
        } else {
            EXPECT_EQ(get<PlayerHandFrozen>(va).hole, get<PlayerHandFrozen>(vb).hole)
                << "seat=" << sa[i].player_index;
        }
    }

    ASSERT_EQ(a.betting_rules.has_value(), b.betting_rules.has_value());
    if (a.betting_rules.has_value()) {
        EXPECT_EQ(*a.betting_rules, *b.betting_rules);
    }
}

} // namespace

TEST(GameMetaInfo, RoundTripDeserializeFromFolderAndFromJsonPath) {
    const auto stamp = chrono::steady_clock::now().time_since_epoch().count();
    const fs::path tmp_root = fs::temp_directory_path() / ("game_meta_roundtrip_" + to_string(stamp));
    fs::create_directories(tmp_root);

    const fs::path cluster_file = tmp_root / "cluster_maps.bin";
    touch_file(cluster_file);

    const fs::path bundle = tmp_root / "bundle";
    ASSERT_TRUE(fs::create_directories(bundle));
    ASSERT_TRUE(fs::is_empty(bundle));

    GameInfo src;
    src.cluster_maps_path = fs::weakly_canonical(cluster_file);
    src.num_players = 2;
    src.small_blind_chips = 2;
    src.big_blind_chips = 4;
    src.starting_stacks_chips = vector<int64_t>{1000, 2000};

    src.flop_cards = array<uint8_t, 3>{
        Card::cardStringToIndex("Ah"),
        Card::cardStringToIndex("Kd"),
        Card::cardStringToIndex("2c"),
    };
    src.turn_card = Card::cardStringToIndex("Qs");
    src.river_card = Card::NOT_SET;

    {
        PlayerHandRange pr0;
        const Hand h0 = HandRange::getHandByIndex(0);
        pr0.range.setWeight(h0[0], h0[1], 2.5);
        const Hand h100 = HandRange::getHandByIndex(100);
        pr0.range.setWeight(h100[0], h100[1], 0.125);
        PlayerHandRange pr1;
        const Hand h10 = HandRange::getHandByIndex(10);
        pr1.range.setWeight(h10[0], h10[1], 0.25);
        const Hand h200 = HandRange::getHandByIndex(200);
        pr1.range.setWeight(h200[0], h200[1], 3.0);
        src.hand_data = {
            PlayerHandSlot{0, PlayerHandEntry(std::move(pr0))},
            PlayerHandSlot{1, PlayerHandEntry(std::move(pr1))},
        };
    }

    src.voluntary_action_history[PREFLOP] = {1, 2, 3};
    src.voluntary_action_history[FLOP] = {42};
    src.voluntary_action_history[TURN] = {};
    src.voluntary_action_history[RIVER] = {9, 8};

    ASSERT_NO_THROW(src.serialize(bundle, false));

    const GameInfo from_dir = GameInfo::deserialize(bundle);
    const GameInfo from_json = GameInfo::deserialize(bundle / "game_info.json");

    expect_meta_equivalent(src, from_dir);
    expect_meta_equivalent(src, from_json);
    expect_meta_equivalent(from_dir, from_json);
}

TEST(GameMetaInfo, MixedRangeAndFrozenHandRoundTrip) {
    const auto stamp = chrono::steady_clock::now().time_since_epoch().count();
    const fs::path tmp_root = fs::temp_directory_path() / ("game_meta_mixed_" + to_string(stamp));
    fs::create_directories(tmp_root);
    touch_file(tmp_root / "cm.bin");

    const fs::path bundle = tmp_root / "bundle";
    ASSERT_TRUE(fs::create_directories(bundle));
    ASSERT_TRUE(fs::is_empty(bundle));

    GameInfo src;
    src.cluster_maps_path = fs::weakly_canonical(tmp_root / "cm.bin");
    src.num_players = 2;
    src.small_blind_chips = 5;
    src.big_blind_chips = 10;
    src.starting_stacks_chips = vector<int64_t>{500, 500};

    src.flop_cards = array<uint8_t, 3>{
        Card::cardStringToIndex("2c"),
        Card::cardStringToIndex("3d"),
        Card::cardStringToIndex("4h"),
    };
    src.turn_card = Card::cardStringToIndex("5s");
    src.river_card = Card::cardStringToIndex("9c");

    {
        PlayerHandRange pr;
        pr.range.setWeight(0, 1, 7.0);
        src.hand_data = {
            PlayerHandSlot{0, PlayerHandEntry(std::move(pr))},
            PlayerHandSlot{
                1,
                PlayerHandEntry(PlayerHandFrozen{
                    Hand(Card::cardStringToIndex("As"), Card::cardStringToIndex("Kh")).sorted()
                })
            },
        };
    }

    ASSERT_NO_THROW(src.serialize(bundle, false));

    const GameInfo loaded = GameInfo::deserialize(bundle);
    expect_meta_equivalent(src, loaded);
}

TEST(GameMetaInfo, RoundTripSparseHandDataOneSeat) {
    const auto stamp = chrono::steady_clock::now().time_since_epoch().count();
    const fs::path tmp_root = fs::temp_directory_path() / ("game_meta_sparse_hands_" + to_string(stamp));
    fs::create_directories(tmp_root);
    touch_file(tmp_root / "cm.bin");

    const fs::path bundle = tmp_root / "bundle";
    ASSERT_TRUE(fs::create_directories(bundle));
    ASSERT_TRUE(fs::is_empty(bundle));

    GameInfo src;
    src.cluster_maps_path = fs::weakly_canonical(tmp_root / "cm.bin");
    src.num_players = 3;
    src.small_blind_chips = 1;
    src.big_blind_chips = 2;
    src.starting_stacks_chips = vector<int64_t>{100, 200, 300};
    {
        PlayerHandRange pr;
        pr.range.setWeight(5, 6, 11.0);
        src.hand_data = {PlayerHandSlot{1, PlayerHandEntry(std::move(pr))}};
    }

    ASSERT_NO_THROW(src.serialize(bundle, false));
    const GameInfo loaded = GameInfo::deserialize(bundle);
    expect_meta_equivalent(src, loaded);
}

TEST(GameMetaInfo, DeserializeRejectsWrongSchemaVersion) {
    const auto stamp = chrono::steady_clock::now().time_since_epoch().count();
    const fs::path tmp_root = fs::temp_directory_path() / ("game_meta_bad_schema_" + to_string(stamp));
    fs::create_directories(tmp_root);
    const fs::path json_path = tmp_root / "game_info.json";
    {
        ofstream out(json_path);
        out << R"({"schema_version":1})";
    }
    EXPECT_THROW(static_cast<void>(GameInfo::deserialize(json_path)), runtime_error);
    {
        ofstream out2(json_path);
        out2 << R"({"schema_version":5,"num_players":1,"small_blind_chips":1,"big_blind_chips":1,"starting_stacks_chips":5,"cluster_maps_path":"","board":{"flop":null,"turn":null,"river":null},"voluntary_action_history":[[],[],[],[]],"hand_data":[null]})";
    }
    EXPECT_THROW(static_cast<void>(GameInfo::deserialize(json_path)), runtime_error);
}

TEST(GameMetaInfo, SerializeRejectsTurnWithoutFullFlop) {
    const auto stamp = chrono::steady_clock::now().time_since_epoch().count();
    const fs::path tmp_root = fs::temp_directory_path() / ("game_meta_bad_board_" + to_string(stamp));
    fs::create_directories(tmp_root);
    const fs::path bundle = tmp_root / "bundle";
    ASSERT_TRUE(fs::create_directories(bundle));
    ASSERT_TRUE(fs::is_empty(bundle));

    GameInfo src;
    src.cluster_maps_path = tmp_root / "cm.bin";
    touch_file(tmp_root / "cm.bin");
    src.num_players = 1;
    src.small_blind_chips = 1;
    src.big_blind_chips = 2;
    src.starting_stacks_chips = int64_t{100};
    src.flop_cards = nullopt;
    src.turn_card = 5;
    src.river_card = Card::NOT_SET;
    src.hand_data = {PlayerHandSlot{0, PlayerHandEntry(PlayerHandRange{HandRange::createUnifromRange()})}};

    EXPECT_THROW(src.serialize(bundle, false), runtime_error);
}

TEST(GameMetaInfo, RoundTripPreflopOnlyEmptyBoard) {
    const auto stamp = chrono::steady_clock::now().time_since_epoch().count();
    const fs::path tmp_root = fs::temp_directory_path() / ("game_meta_preflop_" + to_string(stamp));
    fs::create_directories(tmp_root);
    touch_file(tmp_root / "cm.bin");
    const fs::path bundle = tmp_root / "bundle";
    ASSERT_TRUE(fs::create_directories(bundle));
    ASSERT_TRUE(fs::is_empty(bundle));

    GameInfo src;
    src.cluster_maps_path = fs::weakly_canonical(tmp_root / "cm.bin");
    src.num_players = 1;
    src.small_blind_chips = 25;
    src.big_blind_chips = 50;
    src.starting_stacks_chips = int64_t{5000};
    ASSERT_TRUE(
        !src.flop_cards.has_value() && src.turn_card == Card::NOT_SET && src.river_card == Card::NOT_SET
    );
    src.hand_data = {PlayerHandSlot{0, PlayerHandEntry(PlayerHandRange{HandRange::createUnifromRange()})}};

    ASSERT_NO_THROW(src.serialize(bundle, false));
    const GameInfo loaded = GameInfo::deserialize(bundle / "game_info.json");
    expect_meta_equivalent(src, loaded);
}

TEST(GameMetaInfo, SerializeRequiresEmptyDirWhenOverwriteFalse) {
    const auto stamp = chrono::steady_clock::now().time_since_epoch().count();
    const fs::path tmp_root = fs::temp_directory_path() / ("game_meta_nonempty_" + to_string(stamp));
    fs::create_directories(tmp_root);
    const fs::path bundle = tmp_root / "b";
    fs::create_directories(bundle);
    touch_file(bundle / "junk.txt");

    GameInfo src;
    src.num_players = 1;
    src.small_blind_chips = 1;
    src.big_blind_chips = 2;
    src.starting_stacks_chips = int64_t{400};
    src.hand_data = {PlayerHandSlot{0, PlayerHandEntry(PlayerHandRange{HandRange::createUnifromRange()})}};

    EXPECT_THROW(src.serialize(bundle, false), runtime_error);
}

TEST(GameMetaInfo, DeserializeRejectsHandDataLengthMismatch) {
    const auto stamp = chrono::steady_clock::now().time_since_epoch().count();
    const fs::path tmp_root = fs::temp_directory_path() / ("game_meta_hdlen_" + to_string(stamp));
    fs::create_directories(tmp_root);
    const fs::path json_path = tmp_root / "game_info.json";
    {
        json j;
        j["schema_version"] = 6;
        j["num_players"] = 2;
        j["small_blind_chips"] = 1;
        j["big_blind_chips"] = 1;
        j["starting_stacks_chips"] = json::array({1, 2});
        j["cluster_maps_path"] = "";
        j["board"] = {{"flop", nullptr}, {"turn", nullptr}, {"river", nullptr}};
        j["voluntary_action_history"] = json::array({json::array(), json::array(), json::array(), json::array()});
        j["hand_data"] = json::array({nullptr});
        ofstream out(json_path);
        out << j.dump();
    }
    EXPECT_THROW(static_cast<void>(GameInfo::deserialize(json_path)), runtime_error);
}

TEST(GameMetaInfo, DeserializeRejectsPlayerIndexMismatch) {
    const auto stamp = chrono::steady_clock::now().time_since_epoch().count();
    const fs::path tmp_root = fs::temp_directory_path() / ("game_meta_pidx_" + to_string(stamp));
    fs::create_directories(tmp_root);
    const fs::path json_path = tmp_root / "game_info.json";
    {
        json j;
        j["schema_version"] = 6;
        j["num_players"] = 1;
        j["small_blind_chips"] = 1;
        j["big_blind_chips"] = 1;
        j["starting_stacks_chips"] = 1;
        j["cluster_maps_path"] = "";
        j["board"] = {{"flop", nullptr}, {"turn", nullptr}, {"river", nullptr}};
        j["voluntary_action_history"] = json::array({json::array(), json::array(), json::array(), json::array()});
        j["hand_data"] = json::array({
            json::object({{"player_index", 1}, {"kind", "range"}, {"range_file", "range_p0.bin"}}),
        });
        ofstream out(json_path);
        out << j.dump();
    }
    EXPECT_THROW(static_cast<void>(GameInfo::deserialize(json_path)), runtime_error);
}

TEST(GameMetaInfo, DeserializeRejectsHandSlotNotObject) {
    const auto stamp = chrono::steady_clock::now().time_since_epoch().count();
    const fs::path tmp_root = fs::temp_directory_path() / ("game_meta_hdtype_" + to_string(stamp));
    fs::create_directories(tmp_root);
    const fs::path json_path = tmp_root / "game_info.json";
    {
        json j;
        j["schema_version"] = 6;
        j["num_players"] = 1;
        j["small_blind_chips"] = 1;
        j["big_blind_chips"] = 1;
        j["starting_stacks_chips"] = 1;
        j["cluster_maps_path"] = "";
        j["board"] = {{"flop", nullptr}, {"turn", nullptr}, {"river", nullptr}};
        j["voluntary_action_history"] = json::array({json::array(), json::array(), json::array(), json::array()});
        j["hand_data"] = json::array({json::array({1, 2, 3})});
        ofstream out(json_path);
        out << j.dump();
    }
    EXPECT_THROW(static_cast<void>(GameInfo::deserialize(json_path)), runtime_error);
}

TEST(GameMetaInfo, DeserializeRejectsUnknownHandKind) {
    const auto stamp = chrono::steady_clock::now().time_since_epoch().count();
    const fs::path tmp_root = fs::temp_directory_path() / ("game_meta_kind_" + to_string(stamp));
    fs::create_directories(tmp_root);
    const fs::path json_path = tmp_root / "game_info.json";
    {
        json j;
        j["schema_version"] = 6;
        j["num_players"] = 1;
        j["small_blind_chips"] = 1;
        j["big_blind_chips"] = 1;
        j["starting_stacks_chips"] = 1;
        j["cluster_maps_path"] = "";
        j["board"] = {{"flop", nullptr}, {"turn", nullptr}, {"river", nullptr}};
        j["voluntary_action_history"] = json::array({json::array(), json::array(), json::array(), json::array()});
        j["hand_data"] = json::array({
            json::object(
                {{"player_index", 0}, {"kind", "unknown_kind"}, {"range_file", "range_p0.bin"}}
            ),
        });
        ofstream out(json_path);
        out << j.dump();
    }
    EXPECT_THROW(static_cast<void>(GameInfo::deserialize(json_path)), runtime_error);
}

TEST(GameMetaInfo, SerializeRejectsDuplicateCardOnBoard) {
    const auto stamp = chrono::steady_clock::now().time_since_epoch().count();
    const fs::path tmp_root = fs::temp_directory_path() / ("game_meta_dupboard_" + to_string(stamp));
    fs::create_directories(tmp_root);
    touch_file(tmp_root / "cm.bin");
    const fs::path bundle = tmp_root / "bundle";
    ASSERT_TRUE(fs::create_directories(bundle));
    ASSERT_TRUE(fs::is_empty(bundle));

    GameInfo src;
    src.cluster_maps_path = tmp_root / "cm.bin";
    src.num_players = 1;
    src.small_blind_chips = 1;
    src.big_blind_chips = 2;
    src.starting_stacks_chips = int64_t{50};
    src.flop_cards = array<uint8_t, 3>{0, 0, 1};
    src.hand_data = {PlayerHandSlot{0, PlayerHandEntry(PlayerHandRange{HandRange::createUnifromRange()})}};
    EXPECT_THROW(src.serialize(bundle, false), runtime_error);
}

TEST(GameMetaInfo, SerializeRejectsFrozenHoleOverlappingBoard) {
    const auto stamp = chrono::steady_clock::now().time_since_epoch().count();
    const fs::path tmp_root = fs::temp_directory_path() / ("game_meta_ovrflop_" + to_string(stamp));
    fs::create_directories(tmp_root);
    touch_file(tmp_root / "cm.bin");
    const fs::path bundle = tmp_root / "bundle";
    ASSERT_TRUE(fs::create_directories(bundle));
    ASSERT_TRUE(fs::is_empty(bundle));

    const uint8_t c_as = Card::cardStringToIndex("As");
    GameInfo src;
    src.cluster_maps_path = tmp_root / "cm.bin";
    src.num_players = 1;
    src.small_blind_chips = 1;
    src.big_blind_chips = 2;
    src.starting_stacks_chips = int64_t{50};
    src.flop_cards = array<uint8_t, 3>{c_as, Card::cardStringToIndex("Kd"), Card::cardStringToIndex("2c")};
    src.hand_data = {PlayerHandSlot{
        0,
        PlayerHandEntry(PlayerHandFrozen{
            Hand(c_as, Card::cardStringToIndex("Kh")).sorted()
        })
    }};
    EXPECT_THROW(src.serialize(bundle, false), runtime_error);
}

TEST(GameMetaInfo, SerializeRejectsRiverWithoutTurn) {
    const auto stamp = chrono::steady_clock::now().time_since_epoch().count();
    const fs::path tmp_root = fs::temp_directory_path() / ("game_meta_rivnoturn_" + to_string(stamp));
    fs::create_directories(tmp_root);
    touch_file(tmp_root / "cm.bin");
    const fs::path bundle = tmp_root / "bundle";
    ASSERT_TRUE(fs::create_directories(bundle));
    ASSERT_TRUE(fs::is_empty(bundle));

    GameInfo src;
    src.cluster_maps_path = tmp_root / "cm.bin";
    src.num_players = 1;
    src.small_blind_chips = 1;
    src.big_blind_chips = 2;
    src.starting_stacks_chips = int64_t{50};
    src.flop_cards = array<uint8_t, 3>{0, 1, 2};
    src.turn_card = Card::NOT_SET;
    src.river_card = 10;
    src.hand_data = {PlayerHandSlot{0, PlayerHandEntry(PlayerHandRange{HandRange::createUnifromRange()})}};
    EXPECT_THROW(src.serialize(bundle, false), runtime_error);
}

TEST(GameMetaInfo, RoundTripEmptyHandData) {
    const auto stamp = chrono::steady_clock::now().time_since_epoch().count();
    const fs::path tmp_root = fs::temp_directory_path() / ("game_meta_allnull_" + to_string(stamp));
    fs::create_directories(tmp_root);
    touch_file(tmp_root / "cm.bin");
    const fs::path bundle = tmp_root / "bundle";
    ASSERT_TRUE(fs::create_directories(bundle));
    ASSERT_TRUE(fs::is_empty(bundle));

    GameInfo src;
    src.cluster_maps_path = fs::weakly_canonical(tmp_root / "cm.bin");
    src.num_players = 2;
    src.small_blind_chips = 1;
    src.big_blind_chips = 1;
    src.starting_stacks_chips = vector<int64_t>{10, 20};
    src.hand_data.clear();

    ASSERT_NO_THROW(src.serialize(bundle, false));
    expect_meta_equivalent(src, GameInfo::deserialize(bundle));
}

TEST(GameMetaInfo, SerializeRejectsStartingStacksLengthMismatch) {
    const auto stamp = chrono::steady_clock::now().time_since_epoch().count();
    GameInfo src;
    src.cluster_maps_path = "cm.bin";
    src.num_players = 2;
    src.small_blind_chips = 1;
    src.big_blind_chips = 1;
    src.starting_stacks_chips = vector<int64_t>{100};
    src.hand_data.clear();
    const fs::path bundle = fs::temp_directory_path() / ("game_meta_badstacks_" + to_string(stamp));
    fs::create_directories(bundle);
    ASSERT_TRUE(fs::is_empty(bundle));
    EXPECT_THROW(src.serialize(bundle, false), runtime_error);
}

TEST(GameMetaInfo, SerializeRejectsBigBlindNegative) {
    const auto stamp = chrono::steady_clock::now().time_since_epoch().count();
    GameInfo src;
    src.cluster_maps_path = "x";
    src.num_players = 1;
    src.small_blind_chips = 0;
    src.big_blind_chips = -1;
    src.starting_stacks_chips = int64_t{100};
    src.hand_data.clear();
    const fs::path bundle = fs::temp_directory_path() / ("game_meta_negbb_" + to_string(stamp));
    fs::create_directories(bundle);
    ASSERT_TRUE(fs::is_empty(bundle));
    EXPECT_THROW(src.serialize(bundle, false), runtime_error);
}

TEST(GameMetaInfo, SerializeOverwriteTruePreservesUnrelatedFiles) {
    const auto stamp = chrono::steady_clock::now().time_since_epoch().count();
    const fs::path tmp_root = fs::temp_directory_path() / ("game_meta_ovwr_" + to_string(stamp));
    fs::create_directories(tmp_root);
    touch_file(tmp_root / "cm.bin");
    const fs::path bundle = tmp_root / "bundle";
    fs::create_directories(bundle);
    touch_file(bundle / "keep_me.txt");

    GameInfo src;
    src.cluster_maps_path = fs::weakly_canonical(tmp_root / "cm.bin");
    src.num_players = 1;
    src.small_blind_chips = 1;
    src.big_blind_chips = 2;
    src.starting_stacks_chips = int64_t{100};
    src.hand_data = {PlayerHandSlot{0, PlayerHandEntry(PlayerHandRange{HandRange::createUnifromRange()})}};

    ASSERT_NO_THROW(src.serialize(bundle, true));
    EXPECT_TRUE(fs::exists(bundle / "keep_me.txt"));
    ASSERT_NO_THROW(static_cast<void>(GameInfo::deserialize(bundle)));
}

TEST(GameMetaInfo, DeserializeRejectsFlopWithTooManyCards) {
    const auto stamp = chrono::steady_clock::now().time_since_epoch().count();
    const fs::path tmp_root = fs::temp_directory_path() / ("game_meta_4flop_" + to_string(stamp));
    fs::create_directories(tmp_root);
    const fs::path json_path = tmp_root / "game_info.json";
    {
        json j;
        j["schema_version"] = 6;
        j["num_players"] = 1;
        j["small_blind_chips"] = 1;
        j["big_blind_chips"] = 1;
        j["starting_stacks_chips"] = 1;
        j["cluster_maps_path"] = "";
        j["board"] = {
            {"flop", json::array({0, 1, 2, 3})},
            {"turn", nullptr},
            {"river", nullptr},
        };
        j["voluntary_action_history"] = json::array({json::array(), json::array(), json::array(), json::array()});
        j["hand_data"] = json::array({nullptr});
        ofstream out(json_path);
        out << j.dump();
    }
    EXPECT_THROW(static_cast<void>(GameInfo::deserialize(json_path)), runtime_error);
}

TEST(GameMetaInfo, DeserializeRejectsBoardCardIndexOutOfRange) {
    const auto stamp = chrono::steady_clock::now().time_since_epoch().count();
    const fs::path tmp_root = fs::temp_directory_path() / ("game_meta_badidx_" + to_string(stamp));
    fs::create_directories(tmp_root);
    const fs::path json_path = tmp_root / "game_info.json";
    {
        json j;
        j["schema_version"] = 6;
        j["num_players"] = 1;
        j["small_blind_chips"] = 1;
        j["big_blind_chips"] = 1;
        j["starting_stacks_chips"] = 1;
        j["cluster_maps_path"] = "";
        j["board"] = {
            {"flop", json::array({0, 1, 52})},
            {"turn", nullptr},
            {"river", nullptr},
        };
        j["voluntary_action_history"] = json::array({json::array(), json::array(), json::array(), json::array()});
        j["hand_data"] = json::array({nullptr});
        ofstream out(json_path);
        out << j.dump();
    }
    EXPECT_THROW(static_cast<void>(GameInfo::deserialize(json_path)), runtime_error);
}

TEST(GameMetaInfo, RoundTripBoardIntsInJson) {
    const auto stamp = chrono::steady_clock::now().time_since_epoch().count();
    const fs::path tmp_root = fs::temp_directory_path() / ("game_meta_intboard_" + to_string(stamp));
    fs::create_directories(tmp_root);
    touch_file(tmp_root / "cm.bin");
    const fs::path bundle = tmp_root / "bundle";
    ASSERT_TRUE(fs::create_directories(bundle));
    ASSERT_TRUE(fs::is_empty(bundle));

    GameInfo src;
    src.cluster_maps_path = fs::weakly_canonical(tmp_root / "cm.bin");
    src.num_players = 1;
    src.small_blind_chips = 1;
    src.big_blind_chips = 2;
    src.starting_stacks_chips = int64_t{100};
    src.flop_cards = array<uint8_t, 3>{0, 5, 10};
    src.hand_data = {PlayerHandSlot{0, PlayerHandEntry(PlayerHandRange{HandRange::createUnifromRange()})}};
    ASSERT_NO_THROW(src.serialize(bundle, false));

    const fs::path json_path = bundle / "game_info.json";
    json j = json::parse(ifstream(json_path));
    j["board"]["flop"] = json::array({0, 5, 10});
    j["board"]["turn"] = 20;
    j["board"]["river"] = 30;
    ofstream(json_path) << j.dump();

    const GameInfo loaded = GameInfo::deserialize(bundle);
    ASSERT_TRUE(loaded.flop_cards.has_value());
    EXPECT_EQ(*loaded.flop_cards, (array<uint8_t, 3>{0, 5, 10}));
    EXPECT_EQ(loaded.turn_card, 20u);
    EXPECT_EQ(loaded.river_card, 30u);
}

TEST(GameMetaInfo, UniformStacksSerializeAsJsonInteger) {
    const auto stamp = chrono::steady_clock::now().time_since_epoch().count();
    const fs::path tmp_root = fs::temp_directory_path() / ("game_meta_uniform_json_" + to_string(stamp));
    fs::create_directories(tmp_root);
    touch_file(tmp_root / "cm.bin");
    const fs::path bundle = tmp_root / "bundle";
    ASSERT_TRUE(fs::create_directories(bundle));
    ASSERT_TRUE(fs::is_empty(bundle));

    GameInfo src;
    src.cluster_maps_path = fs::weakly_canonical(tmp_root / "cm.bin");
    src.num_players = 3;
    src.small_blind_chips = 1;
    src.big_blind_chips = 2;
    src.starting_stacks_chips = vector<int64_t>{99, 99, 99};
    src.hand_data.clear();

    ASSERT_NO_THROW(src.serialize(bundle, false));
    const json j = json::parse(ifstream(bundle / "game_info.json"));
    EXPECT_EQ(j.at("schema_version"), 6);
    EXPECT_EQ(j.at("small_blind_chips").get<int64_t>(), 1);
    EXPECT_EQ(j.at("big_blind_chips").get<int64_t>(), 2);
    EXPECT_TRUE(j.at("starting_stacks_chips").is_number_integer());
    EXPECT_EQ(j.at("starting_stacks_chips").get<int64_t>(), 99);
    const json& hd = j.at("hand_data");
    ASSERT_TRUE(hd.is_array());
    EXPECT_TRUE(hd.empty());
}

TEST(GameMetaInfo, BettingRulesRoundTrip) {
    const auto stamp = chrono::steady_clock::now().time_since_epoch().count();
    const fs::path tmp_root = fs::temp_directory_path() / ("game_meta_bet_rules_" + to_string(stamp));
    fs::create_directories(tmp_root);
    touch_file(tmp_root / "cm.bin");
    const fs::path bundle = tmp_root / "bundle";
    ASSERT_TRUE(fs::create_directories(bundle));
    ASSERT_TRUE(fs::is_empty(bundle));

    GameInfo src;
    src.cluster_maps_path = fs::weakly_canonical(tmp_root / "cm.bin");
    src.num_players = 2;
    src.small_blind_chips = 2;
    src.big_blind_chips = 4;
    src.starting_stacks_chips = int64_t{400};
    src.flop_cards = array<uint8_t, 3>{
        Card::cardStringToIndex("2c"),
        Card::cardStringToIndex("3d"),
        Card::cardStringToIndex("4h"),
    };
    src.turn_card = Card::NOT_SET;
    src.river_card = Card::NOT_SET;
    src.voluntary_action_history[PREFLOP] = {4, 4};
    src.hand_data = {
        PlayerHandSlot{0, PlayerHandEntry(PlayerHandRange{HandRange::createUnifromRange()})},
        PlayerHandSlot{1, PlayerHandEntry(PlayerHandRange{HandRange::createUnifromRange()})},
    };
    src.betting_rules = makeTwoPlayerPostflopBetRules();

    ASSERT_NO_THROW(src.serialize(bundle, false));
    const json j = json::parse(ifstream(bundle / "game_info.json"));
    ASSERT_TRUE(j.contains("betting_rules"));
    EXPECT_EQ(
        j.at("betting_rules").at("id").get<string>(),
        string(ActionIdAsChipsMapper::BetSizeRules::k_json_format_id)
    );

    const GameInfo loaded = GameInfo::deserialize(bundle);
    expect_meta_equivalent(src, loaded);
}

TEST(GameMetaInfo, BettingRulesWrongJsonIdThrows) {
    const auto stamp = chrono::steady_clock::now().time_since_epoch().count();
    const fs::path tmp_root = fs::temp_directory_path() / ("game_meta_bet_rules_bad_" + to_string(stamp));
    fs::create_directories(tmp_root);
    touch_file(tmp_root / "cm.bin");
    const fs::path bundle = tmp_root / "bundle";
    ASSERT_TRUE(fs::create_directories(bundle));
    ASSERT_TRUE(fs::is_empty(bundle));

    GameInfo src;
    src.cluster_maps_path = fs::weakly_canonical(tmp_root / "cm.bin");
    src.num_players = 2;
    src.small_blind_chips = 2;
    src.big_blind_chips = 4;
    src.starting_stacks_chips = int64_t{400};
    src.flop_cards = array<uint8_t, 3>{
        Card::cardStringToIndex("2c"),
        Card::cardStringToIndex("3d"),
        Card::cardStringToIndex("4h"),
    };
    src.turn_card = Card::NOT_SET;
    src.river_card = Card::NOT_SET;
    src.voluntary_action_history[PREFLOP] = {4, 4};
    src.hand_data = {
        PlayerHandSlot{0, PlayerHandEntry(PlayerHandRange{HandRange::createUnifromRange()})},
        PlayerHandSlot{1, PlayerHandEntry(PlayerHandRange{HandRange::createUnifromRange()})},
    };
    src.betting_rules = makeTwoPlayerPostflopBetRules();
    ASSERT_NO_THROW(src.serialize(bundle, false));

    const fs::path json_path = bundle / "game_info.json";
    json j = json::parse(ifstream(json_path));
    j["betting_rules"]["id"] = "wrong_format_id";
    ofstream(json_path) << j.dump();

    EXPECT_THROW(static_cast<void>(GameInfo::deserialize(bundle)), runtime_error);
}
