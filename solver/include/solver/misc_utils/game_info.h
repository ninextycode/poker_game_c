#pragma once

#include "hand_data/hand.h"
#include "round_view/action_history.h"
#include "solver/game_node/action_id_as_chips_rules.h"
#include "solver/round_cards/hand_range.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <variant>
#include <vector>

using namespace std;

/// In-memory 1326 weights for one seat. On disk, weights live in `range_p{seat}.bin` next to `game_info.json`;
/// JSON still carries a `range_file` string only to locate the file when deserializing (any relative name).
struct PlayerHandRange {
    HandRange range;
};

/// Fixed two-card hole for one seat (low–high).
struct PlayerHandFrozen {
    Hand hole{};
};

/// Per-seat hole: either a full 1326 weight table or a frozen hand.
using PlayerHandEntry = std::variant<PlayerHandRange, PlayerHandFrozen>;

/// One seat that carries modeled hole data (typically alive at the line). Dead seats are omitted from
/// `GameInfo::hand_data` entirely.
struct PlayerHandSlot {
    int player_index;
    PlayerHandEntry hand;
};

/// Snapshot of game setup: stacks, blinds, board through river, per-player ranges or frozen hands,
/// cluster-map path, and voluntary action history (from `RoundView::getVoluntaryActionHistory()`).
///
/// Per-seat starting stacks in chips **before blinds** (tournament buy-in / sit-down stack).
using StartingStacksChips = std::variant<int64_t, std::vector<int64_t>>;

/// **JSON schema** (`game_info.json`):
/// - `schema_version` (int): must be `6`.
/// - `num_players` (int).
/// - `small_blind_chips` (int64): small blind in chips.
/// - `big_blind_chips` (int64): big blind in chips.
/// - `starting_stacks_chips`: either a JSON integer (all seats share that stack before blinds) or a JSON
///   array of int64 of length `num_players` (seat `0..num_players-1`). On serialize, an all-equal vector
///   is written as a single integer.
/// - `cluster_maps_path` (string): relative to JSON parent when relative; else absolute.
/// - `board` (object):
///   - `flop`: JSON `null` (no flop) or a JSON array of **exactly 3** card strings or ints `0..51`.
///   - `turn` / `river`: JSON `null` or omitted = unset (`Card::NOT_SET`); otherwise a **single** card string
///     or int `0..51`. A set `turn` requires `flop`; a set `river` requires `turn`.
/// - `hand_data` (array): **only seats with hole modeling** (e.g. alive). Length is **not** `num_players`.
///   Each element is a JSON object with:
///   - `player_index` (int, required): seat `0..num_players-1`.
///   - `kind` (string): `"range"` or `"frozen_hand"`.
///   - `range_file` (string): for `range`, path relative to the JSON directory to the `.bin` file (serialize
///     writes `range_p{player_index}.bin`).
///   - `cards` (array of 2 strings or ints): hole cards for `frozen_hand`.
///   **Legacy** (still accepted on deserialize): `hand_data` may be a length-`num_players` array where index
///   `i` is seat `i`, each entry JSON `null` or an object (with optional `player_index` that must match `i`).
/// - `voluntary_action_history`: four streets (preflop..river); each street is a JSON array of ints — same
///   encoding as voluntary lines in `RoundView::collectBet` / `RoundNode::applyStageBets` (chip put in or
///   `-1` fold). **Blind posts are omitted** (use `small_blind_chips` / `big_blind_chips`). Mirrors
///   `RoundView::getVoluntaryActionHistory()`.
/// - `betting_rules` (object, optional): `ActionIdAsChipsMapper::BetSizeRules` as JSON (includes required
///   `"id"` tag); omitted when not used.
///
/// Range binaries: same layout as `HandRange::serialize` (magic + 1326 little-endian doubles).
struct GameInfo {
    filesystem::path cluster_maps_path;
    int num_players = 0;
    int64_t small_blind_chips = 0;
    int64_t big_blind_chips = 0;
    StartingStacksChips starting_stacks_chips{};

    /// Community cards: `flop_cards` absent until the flop is known; `turn_card` / `river_card` use
    /// `Card::NOT_SET` until that street is known.
    optional<array<uint8_t, 3>> flop_cards;
    uint8_t turn_card = Card::NOT_SET;
    uint8_t river_card = Card::NOT_SET;

    /// Only seats with range/frozen data (dead / inactive seats are omitted).
    vector<PlayerHandSlot> hand_data;
    RoundActions voluntary_action_history = initialRoundActions();

    /// When set, serialized under `betting_rules` for tools that must rebuild the same legal-action grid.
    optional<ActionIdAsChipsMapper::BetSizeRules> betting_rules;

    void serialize(const filesystem::path& dir, bool overwrite = false) const;
    static GameInfo deserialize(const filesystem::path& json_path_or_dir);
};
