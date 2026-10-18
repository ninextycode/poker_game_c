#include "solver/serialization/game_info.h"

#include "hand_data/stage.h"
#include "solver/game_node/round_node.h"

#include <algorithm>
#include <array>
#include <fstream>
#include <optional>
#include <set>
#include <stdexcept>
#include <unordered_map>
#include <variant>

#include <nlohmann/json.hpp>

using json = nlohmann::json;
using namespace std;
namespace fs = filesystem;
using path = fs::path;

namespace {

constexpr const char* k_kind_range = "range";
constexpr const char* k_kind_frozen = "frozen_hand";

path resolve_input_to_json_file(const path& json_path_or_dir) {
    error_code ec;
    if (fs::exists(json_path_or_dir, ec) && fs::is_directory(json_path_or_dir, ec)) {
        return json_path_or_dir / "game_info.json";
    }
    return json_path_or_dir;
}

path canonical_bundle_dir(const path& dir) {
    error_code ec;
    const path c = fs::weakly_canonical(fs::absolute(dir), ec);
    return ec ? fs::absolute(dir) : c;
}

string cluster_maps_path_for_json(const path& bundle_dir, const path& cluster_maps_path) {
    if (cluster_maps_path.empty()) {
        return string{};
    }
    error_code ec;
    path cluster = cluster_maps_path;
    if (!cluster.is_absolute()) {
        path joined = bundle_dir / cluster_maps_path;
        cluster = fs::weakly_canonical(joined, ec);
        if (ec) {
            cluster = std::move(joined);
        }
    } else {
        const path c = fs::weakly_canonical(cluster, ec);
        if (!ec) {
            cluster = c;
        }
    }
    path rel = fs::relative(cluster, bundle_dir, ec);
    if (ec) {
        return cluster.generic_string();
    }
    const path norm = rel.lexically_normal();
    for (const path& comp : norm) {
        if (comp == "..") {
            return cluster.generic_string();
        }
    }
    return norm.generic_string();
}

path resolve_stored_path(const path& json_parent, const string& stored) {
    if (stored.empty()) {
        return path{};
    }
    path p(stored);
    const path abs = p.is_absolute() ? p : (json_parent / p);
    error_code ec;
    const path c = fs::weakly_canonical(abs, ec);
    return ec ? abs : c;
}

json round_actions_to_json(const RoundActions& ra) {
    json streets = json::array();
    for (int s = PREFLOP; s <= RIVER; ++s) {
        streets.push_back(ra[static_cast<size_t>(s)]);
    }
    return streets;
}

RoundActions round_actions_from_json(const json& j) {
    if (!j.is_array() || j.size() != 4) {
        throw runtime_error("GameInfo: voluntary_action_history must be a JSON array of length 4");
    }
    RoundActions out = initialRoundActions();
    for (size_t i = 0; i < 4; ++i) {
        if (!j[i].is_array()) {
            throw runtime_error("GameInfo: voluntary_action_history[" + to_string(i) + "] must be a JSON array");
        }
        out[i] = j[i].get<vector<int>>();
    }
    return out;
}

uint8_t card_from_json_elem(const json& elem) {
    if (elem.is_string()) {
        return Card::cardStringToIndex(elem.get<string>());
    }
    if (elem.is_number_integer()) {
        const int v = elem.get<int>();
        if (v < 0 || v > 51) {
            throw runtime_error("GameInfo: card index out of 0..51");
        }
        return static_cast<uint8_t>(v);
    }
    throw runtime_error("GameInfo: card must be a string or integer");
}

optional<array<uint8_t, 3>> flop_from_json(const json& j, const char* ctx) {
    if (j.is_null()) {
        return nullopt;
    }
    if (!j.is_array() || j.size() != 3) {
        throw runtime_error(string("GameInfo: ") + ctx + " must be null or a JSON array of length 3");
    }
    return array<uint8_t, 3>{
        card_from_json_elem(j[0]),
        card_from_json_elem(j[1]),
        card_from_json_elem(j[2]),
    };
}

json flop_to_json(const optional<array<uint8_t, 3>>& flop) {
    if (!flop.has_value()) {
        return json(nullptr);
    }
    json arr = json::array();
    for (uint8_t c : *flop) {
        arr.push_back(Card::cardIndexToString(c));
    }
    return arr;
}

uint8_t board_street_card_from_json(const json& board, const char* key, const char* ctx) {
    if (!board.contains(key) || board.at(key).is_null()) {
        return Card::NOT_SET;
    }
    const json& e = board.at(key);
    if (e.is_array()) {
        throw runtime_error(
            string("GameInfo: ") + ctx + " must be null, omitted, or a single card (not an array)"
        );
    }
    return card_from_json_elem(e);
}

json board_street_card_to_json(uint8_t c) {
    if (c == Card::NOT_SET) {
        return json(nullptr);
    }
    return Card::cardIndexToString(c);
}

void validate_all_cards_disjoint(const GameInfo& g) {
    set<uint8_t> seen;
    auto mark = [&](uint8_t c) {
        if (!seen.insert(c).second) {
            throw runtime_error("GameInfo: duplicate card index on board or frozen hands");
        }
    };
    if (g.flop_cards.has_value()) {
        for (uint8_t c : *g.flop_cards) {
            mark(c);
        }
    }
    if (g.turn_card != Card::NOT_SET) {
        mark(g.turn_card);
    }
    if (g.river_card != Card::NOT_SET) {
        mark(g.river_card);
    }
    for (const auto& [_, entry] : g.hand_data) {
        if (const auto* hole = get_if<Hand>(&entry)) {
            const Hand h = hole->sorted();
            if (h[0] == h[1]) {
                throw runtime_error("GameInfo: frozen_hand requires two distinct cards");
            }
            mark(h[0]);
            mark(h[1]);
        }
    }
}

Hand frozen_hand_from_json(const json& j) {
    if (!j.is_array() || j.size() != 2) {
        throw runtime_error("GameInfo: frozen_hand cards must be a JSON array of length 2");
    }
    const uint8_t c0 = card_from_json_elem(j[0]);
    const uint8_t c1 = card_from_json_elem(j[1]);
    if (c0 == c1) {
        throw runtime_error("GameInfo: frozen_hand cards must be distinct");
    }
    return Hand(min(c0, c1), max(c0, c1));
}

json frozen_hand_to_json(const Hand& h) {
    return json::array({Card::cardIndexToString(h[0]), Card::cardIndexToString(h[1])});
}

string range_bin_filename(int player_index) {
    return "range_p" + to_string(player_index) + ".bin";
}

StartingStacksChips starting_stacks_chips_from_json(const json& ssc) {
    if (ssc.is_number_integer()) {
        return ssc.get<int64_t>();
    }
    if (ssc.is_array()) {
        return ssc.get<vector<int64_t>>();
    }
    throw runtime_error(
        "GameInfo: starting_stacks_chips must be a JSON integer or array of integers"
    );
}

json starting_stacks_chips_to_json(const StartingStacksChips& v) {
    if (holds_alternative<int64_t>(v)) {
        return get<int64_t>(v);
    }
    const auto& vec = get<vector<int64_t>>(v);
    if (!vec.empty()) {
        const int64_t first = vec.front();
        bool all_same = true;
        for (int64_t x : vec) {
            if (x != first) {
                all_same = false;
                break;
            }
        }
        if (all_same) {
            return first;
        }
    }
    return vec;
}

void validate_for_roundtrip(const GameInfo& g) {
    if (g.num_players < 1) {
        throw runtime_error("GameInfo: num_players must be >= 1");
    }
    if (holds_alternative<int64_t>(g.starting_stacks_chips)) {
        const int64_t v = get<int64_t>(g.starting_stacks_chips);
        if (v < 0) {
            throw runtime_error("GameInfo: starting_stacks_chips (uniform) must be non-negative");
        }
    } else {
        const auto& stacks = get<vector<int64_t>>(g.starting_stacks_chips);
        if (static_cast<int>(stacks.size()) != g.num_players) {
            throw runtime_error("GameInfo: starting_stacks_chips array must have length num_players");
        }
        for (int64_t s : stacks) {
            if (s < 0) {
                throw runtime_error("GameInfo: starting_stacks_chips entries must be non-negative");
            }
        }
    }
    if (g.small_blind_chips < 0) {
        throw runtime_error("GameInfo: small_blind_chips must be non-negative");
    }
    if (g.big_blind_chips < 0) {
        throw runtime_error("GameInfo: big_blind_chips must be non-negative");
    }
    if (g.turn_card != Card::NOT_SET && !g.flop_cards.has_value()) {
        throw runtime_error("GameInfo: board.turn requires board.flop (3 cards)");
    }
    if (g.river_card != Card::NOT_SET && g.turn_card == Card::NOT_SET) {
        throw runtime_error("GameInfo: board.river requires board.turn");
    }
    for (const auto& [seat, _] : g.hand_data) {
        if (seat < 0 || seat >= g.num_players) {
            throw runtime_error(
                "GameInfo: hand_data seat out of range for num_players=" + to_string(g.num_players)
            );
        }
    }
    validate_all_cards_disjoint(g);
}

PlayerHandEntry hand_entry_from_json(const json& o, const path& json_parent) {
    const string kind = o.at("kind").get<string>();
    if (kind == k_kind_range) {
        const string rel = o.at("range_file").get<string>();
        return PlayerHandEntry(HandRange::deserialize(json_parent / path(rel)));
    }
    if (kind == k_kind_frozen) {
        return PlayerHandEntry(frozen_hand_from_json(o.at("cards")));
    }
    throw runtime_error("GameInfo: unknown hand_data.kind \"" + kind + "\"");
}

void deserialize_hand_data_array(
    const json& hd,
    int num_players,
    const path& json_parent,
    unordered_map<int, PlayerHandEntry>& out
) {
    out.clear();
    if (!hd.is_array()) {
        throw runtime_error("GameInfo: hand_data must be an array");
    }
    if (static_cast<int>(hd.size()) == num_players) {
        for (size_t i = 0; i < hd.size(); ++i) {
            if (hd[i].is_null()) {
                continue;
            }
            if (!hd[i].is_object()) {
                throw runtime_error(
                    "GameInfo: hand_data[" + to_string(i) + "] must be null (legacy) or a JSON object"
                );
            }
            int seat = static_cast<int>(i);
            if (hd[i].contains("player_index")) {
                seat = hd[i].at("player_index").get<int>();
                if (seat != static_cast<int>(i)) {
                    throw runtime_error(
                        "GameInfo: legacy hand_data[" + to_string(i) + "].player_index must equal array index"
                    );
                }
            }
            const PlayerHandEntry entry = hand_entry_from_json(hd[i], json_parent);
            if (!out.emplace(seat, entry).second) {
                throw runtime_error("GameInfo: duplicate hand_data seat " + to_string(seat));
            }
        }
        return;
    }

    for (size_t k = 0; k < hd.size(); ++k) {
        if (!hd[k].is_object()) {
            throw runtime_error("GameInfo: sparse hand_data[" + to_string(k) + "] must be a JSON object");
        }
        if (!hd[k].contains("player_index")) {
            throw runtime_error("GameInfo: sparse hand_data[" + to_string(k) + "] requires player_index");
        }
        const int pi = hd[k].at("player_index").get<int>();
        if (pi < 0 || pi >= num_players) {
            throw runtime_error("GameInfo: hand_data player_index out of range");
        }
        const PlayerHandEntry entry = hand_entry_from_json(hd[k], json_parent);
        if (!out.emplace(pi, entry).second) {
            throw runtime_error("GameInfo: duplicate hand_data player_index " + to_string(pi));
        }
    }
}

GameInfo deserialize_from_json(const json& j, const path& json_parent) {
    GameInfo g;
    g.cluster_maps_path = resolve_stored_path(json_parent, j.at("cluster_maps_path").get<string>());
    g.num_players = j.at("num_players").get<int>();
    g.small_blind_chips = j.at("small_blind_chips").get<int64_t>();
    g.big_blind_chips = j.at("big_blind_chips").get<int64_t>();
    g.starting_stacks_chips = starting_stacks_chips_from_json(j.at("starting_stacks_chips"));

    const json& b = j.at("board");
    g.flop_cards = flop_from_json(b.at("flop"), "board.flop");
    g.turn_card = board_street_card_from_json(b, "turn", "board.turn");
    g.river_card = board_street_card_from_json(b, "river", "board.river");

    g.voluntary_action_history = round_actions_from_json(j.at("voluntary_action_history"));

    deserialize_hand_data_array(j.at("hand_data"), g.num_players, json_parent, g.hand_data);

    if (j.contains("betting_rules") && !j.at("betting_rules").is_null()) {
        const json& br = j.at("betting_rules");
        if (!br.is_object()) {
            throw runtime_error("GameInfo: betting_rules must be a JSON object or null");
        }
        g.betting_rules = ActionIdAsChipsMapper::BetSizeRules::from_json(br);
    }

    validate_for_roundtrip(g);
    return g;
}

json hand_data_element_to_json(int player_index, const PlayerHandEntry& entry) {
    json o;
    o["player_index"] = player_index;
    if (holds_alternative<HandRange>(entry)) {
        o["kind"] = k_kind_range;
        o["range_file"] = range_bin_filename(player_index);
        return o;
    }
    o["kind"] = k_kind_frozen;
    o["cards"] = frozen_hand_to_json(get<Hand>(entry));
    return o;
}

} // namespace

void GameInfo::serialize(const fs::path& dir, bool overwrite) const {
    validate_for_roundtrip(*this);

    error_code ec;
    if (!overwrite) {
        if (!fs::exists(dir, ec) || !fs::is_directory(dir, ec)) {
            throw runtime_error(
                "GameInfo::serialize: directory must exist when overwrite is false: " + dir.string()
            );
        }
        if (!fs::is_empty(dir, ec)) {
            throw runtime_error(
                "GameInfo::serialize: directory must be empty when overwrite is false: " + dir.string()
            );
        }
    } else {
        if (fs::exists(dir, ec) && !fs::is_directory(dir, ec)) {
            throw runtime_error(
                "GameInfo::serialize: path exists and is not a directory: " + dir.string()
            );
        }
        fs::create_directories(dir, ec);
        if (!fs::is_directory(dir, ec)) {
            throw runtime_error("GameInfo::serialize: could not create directory " + dir.string());
        }
    }

    const path bundle_dir = canonical_bundle_dir(dir);
    const string cluster_json = cluster_maps_path_for_json(bundle_dir, cluster_maps_path);

    json j;
    j["schema_version"] = 6;
    j["num_players"] = num_players;
    j["small_blind_chips"] = small_blind_chips;
    j["big_blind_chips"] = big_blind_chips;
    j["starting_stacks_chips"] = starting_stacks_chips_to_json(starting_stacks_chips);
    j["cluster_maps_path"] = cluster_json;
    json board;
    board["flop"] = flop_to_json(flop_cards);
    board["turn"] = board_street_card_to_json(turn_card);
    board["river"] = board_street_card_to_json(river_card);
    j["board"] = board;
    j["voluntary_action_history"] = round_actions_to_json(voluntary_action_history);

    vector<int> hand_seats;
    hand_seats.reserve(hand_data.size());
    for (const auto& [seat, _] : hand_data) {
        hand_seats.push_back(seat);
    }
    sort(hand_seats.begin(), hand_seats.end());

    json hd = json::array();
    for (int seat : hand_seats) {
        const PlayerHandEntry& entry = hand_data.at(seat);
        if (const auto* pr = get_if<HandRange>(&entry)) {
            pr->serialize(dir / range_bin_filename(seat));
        }
        hd.push_back(hand_data_element_to_json(seat, entry));
    }
    j["hand_data"] = hd;

    if (betting_rules.has_value()) {
        j["betting_rules"] = betting_rules->to_json();
    }

    const path json_path = dir / "game_info.json";
    ofstream out(json_path);
    if (!out) {
        throw runtime_error("GameInfo::serialize: cannot write " + json_path.string());
    }
    out << j.dump(2);
    if (!out) {
        throw runtime_error("GameInfo::serialize: write failed for " + json_path.string());
    }
}

GameInfo GameInfo::deserialize(const fs::path& json_path_or_dir) {
    const path json_file = resolve_input_to_json_file(json_path_or_dir);
    error_code ec;
    if (!fs::exists(json_file, ec) || !fs::is_regular_file(json_file, ec)) {
        throw runtime_error("GameInfo::deserialize: expected game_info.json at " + json_file.string());
    }

    path json_parent = json_file.parent_path();
    if (json_parent.empty()) {
        json_parent = fs::current_path();
    }
    json_parent = fs::absolute(json_parent);
    json_parent = canonical_bundle_dir(json_parent);

    ifstream in(json_file);
    if (!in) {
        throw runtime_error("GameInfo::deserialize: cannot read " + json_file.string());
    }
    json j = json::parse(in, nullptr, true, true);

    const int ver = j.at("schema_version").get<int>();
    if (ver != 6) {
        throw runtime_error(
            "GameInfo::deserialize: only schema_version 6 is supported "
            "(got " + to_string(ver) + ")"
        );
    }
    return deserialize_from_json(j, json_parent);
}


double game_info_utils::blindValueDeadPlayers(const GameInfo& g) {
    double value_bb = 0.0;
    if (!g.hand_data.contains(0)) {
        value_bb += double(g.small_blind_chips) / double(g.big_blind_chips);
    }
    if (!g.hand_data.contains(1)) {
        value_bb += 1.0;
    }
    return value_bb;
}


double game_info_utils::deadPlayersMoneyBb(const GameInfo& g, const RoundNode& root) {
    const vector<double> bets_bb = root.getRoundView().getPlayerBetsBBTotal();
    if (int(bets_bb.size()) != g.num_players) {
        throw runtime_error(
            "game_info_utils::deadPlayersMoneyBb: root node has " + to_string(bets_bb.size())
            + " seats, game_info has " + to_string(g.num_players)
        );
    }

    double dead_money_bb = 0.0;
    for (int seat = 0; seat < g.num_players; ++seat) {
        if (!g.hand_data.contains(seat)) {
            dead_money_bb += bets_bb[seat];
        }
    }
    return dead_money_bb;
}


double game_info_utils::getStartingStackBb(const GameInfo& g) {
    if (g.big_blind_chips <= 0) {
        throw runtime_error("strategy_vs_uniform: big_blind_chips must be positive");
    }
    if (const int64_t* s = get_if<int64_t>(&g.starting_stacks_chips)) {
        return double(*s) / double(g.big_blind_chips);
    }
    if (const auto* stacks = get_if<vector<int64_t>>(&g.starting_stacks_chips)) {
        if (int(stacks->size()) != g.num_players) {
            throw runtime_error("strategy_vs_uniform: starting_stacks_chips length mismatch");
        }
        const int64_t s0 = stacks->front();
        for (int64_t v : *stacks) {
            if (v != s0) {
                throw runtime_error("strategy_vs_uniform: uniform starting stacks required");
            }
        }
        return double(s0) / double(g.big_blind_chips);
    }
    throw runtime_error("strategy_vs_uniform: starting_stacks_chips is missing");
}


shared_ptr<const RoundNode> game_info_utils::buildRootRoundNode(
    const GameInfo& g,
    const shared_ptr<ActionIdAsChipsMapper>& mapper,
    vector<Hand> hands
) {
    const double stack_bb = getStartingStackBb(g);
    const vector<int>& preflop = g.voluntary_action_history[PREFLOP];

    if (hands.empty()) {
        hands = vector<Hand>(g.num_players, EMPTY_HAND);
    }

    shared_ptr<const RoundNode> cur = RoundNode::applyInitialActions(
        stack_bb,
        g.num_players,
        mapper,
        std::move(hands),
        preflop,
        *g.flop_cards
    );

    return cur;
}