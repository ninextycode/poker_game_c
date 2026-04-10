"""13×13 poker hand-chart strategy mix from a regret checkpoint (see regret_checkpoints.ipynb).

Unweighted aggregation is :func:`collect_strategy_mix_grid`. Range-weighted grids (path
probability along ``path_streets`` × CFR at each hero decision) use
:func:`collect_weighted_strategy_mix_grid` / :class:`RangeWeightedStrategyMixPlot`.

Heavy I/O (cluster maps + regret checkpoint) happens only when constructing
`hollow_explore.StrategyExplorer`. For automated checks, run the lightweight unit tests
(`test_strategy_mix_grid_unit.py`) in a single process — do not spin up repeated explorer loads.
"""

from __future__ import annotations

from collections.abc import Iterable, Mapping, Sequence
from dataclasses import dataclass
from typing import Any

import matplotlib.pyplot as plt
import numpy as np
from matplotlib.figure import Figure
from matplotlib.patches import Rectangle

import solver_py as sp

from hollow_explore import StrategyExplorer

RANK_LABELS = ("2", "3", "4", "5", "6", "7", "8", "9", "T", "J", "Q", "K", "A")
# Matches `game_model::Card`: suit 0–3 is s, h, c, d
SUIT_CHARS = "shcd"


def format_card_short(card_idx: int) -> str:
    """Human-readable card like ``As`` or ``Td`` (rank + suit)."""
    return RANK_LABELS[card_rank(card_idx)] + SUIT_CHARS[card_suit(card_idx)]


def card_index_from_short(label: str) -> int:
    """Parse a two-character label (``'As'``, ``'Td'``) into card index ``0..51``."""
    s = label.strip()
    if len(s) != 2:
        raise ValueError(f"expected two-character card label, got {label!r}")
    rch, sch = s[0].upper(), s[1].lower()
    rank_by_label = {RANK_LABELS[i]: i for i in range(13)}
    if rch not in rank_by_label:
        raise ValueError(f"bad rank {rch!r} (use 2–9, T, J, Q, K, A)")
    r = rank_by_label[rch]
    if sch not in SUIT_CHARS:
        raise ValueError(f"bad suit {sch!r} (expected one of {SUIT_CHARS!r}: spades, hearts, clubs, diamonds)")
    return r * 4 + SUIT_CHARS.index(sch)


def flop_from_labels(a: str, b: str, c: str) -> list[int]:
    """Three ``'As'``-style labels → ``board`` for :func:`collect_strategy_mix_grid`."""
    return [card_index_from_short(a), card_index_from_short(b), card_index_from_short(c)]


def flop_cards_from_community(comm: Sequence[int]) -> list[int]:
    """First three real board cards from a 5-slot community list (skips ``CARD_NOT_SET``)."""
    ns = int(sp.CARD_NOT_SET)
    return [int(c) for c in comm if int(c) != ns][:3]


def format_flop_suptitle(comm: Sequence[int]) -> str:
    """Large headline text for plots, e.g. ``Flop: As Kh 7d``."""
    flop = flop_cards_from_community(comm)
    if len(flop) < 3:
        return "Flop: ?"
    return "Flop:  " + "  ".join(format_card_short(c) for c in flop)


def card_rank(card_idx: int) -> int:
    """Rank 0 = deuce … 12 = ace (matches `Card` in game_model)."""
    return card_idx // 4


def card_suit(card_idx: int) -> int:
    return card_idx % 4


def chart_cell_indices(c1: int, c2: int) -> tuple[int, int]:
    """
    Map two hole cards to a 13×13 chart cell.

    Top-left (0,0) is AA; bottom-right (12,12) is 22.
    Upper triangle (i < j): suited; lower triangle (i > j): offsuit; diagonal: pairs.
    """
    r1, s1 = card_rank(c1), card_suit(c1)
    r2, s2 = card_rank(c2), card_suit(c2)
    if r1 == r2:
        i = j = 12 - r1
        return i, j
    rh, rl = (r1, r2) if r1 > r2 else (r2, r1)
    if s1 == s2:
        i = 12 - rh
        j = 12 - rl
        assert i < j
        return i, j
    i = 12 - rl
    j = 12 - rh
    assert i > j
    return i, j


def fill_single_player_round_cards(
    rc: sp.RoundCards,
    hole: tuple[int, int],
    board: Sequence[int],
) -> None:
    """Set `RoundCards(1)` to one hero hand and community cards for the current street."""
    c1, c2 = hole
    rc.reset()
    rc.set_hands([[c1, c2]])
    n = len(board)
    if n == 0:
        return
    if n < 3:
        raise ValueError("board must be empty, or have at least 3 cards (flop)")
    rc.set_flop([board[0], board[1], board[2]])
    if n >= 4:
        rc.set_turn(board[3])
    if n >= 5:
        rc.set_river(board[4])
    if n not in (3, 4, 5):
        raise ValueError("board length must be 0, 3, 4, or 5")


def sort_actions_cold_to_hot(action_ids: Sequence[int]) -> list[int]:
    """Sort for display: fold ``-1`` first, then ``0`` (check/call), then chip amounts ascending."""
    def sort_key(a: int) -> tuple[int, int]:
        if a < 0:
            return (0, a)
        if a == 0:
            return (1, 0)
        return (2, a)

    return sorted(action_ids, key=sort_key)


@dataclass
class StrategyMixGridResult:
    """
    Aggregated regret-sum strategy per 13×13 cell (mean over concrete combos in cell).

    Miss breakdown:
    - ``misses_cluster_key``: canonical hand/board not in cluster map (``try_build_infoset_key``).
    - ``misses_no_regret``: cluster key ok, but checkpoint has no row for that infoset key.
    - ``misses_len_mismatch``: regret length ≠ current legal action count (unexpected).
    """

    legal_actions: list[int]
    action_order: list[int]
    mix: np.ndarray  # shape (13, 13, n_actions), NaN where no data
    counts: np.ndarray  # shape (13, 13), number of combos averaged per cell
    hits: int
    misses: int
    misses_cluster_key: int = 0
    misses_no_regret: int = 0
    misses_len_mismatch: int = 0


@dataclass
class WeightedStrategyMixGridResult:
    """
    Range-weighted strategy mix: each combo has ``path_prob_1326[k] = ∏ σ_t(a_t|h)`` over
    prior hero decisions along ``path_streets`` (no Bayes normalization across hands).

    ``mix`` uses weights ``w_h = path_prob_1326[k]`` at the **final** node; ``cell_height_13x13``
    is the mean ``w_h`` over **all** unordered pairs in each chart cell (zeros included).

    To compare with the unweighted grid at the same final node, call
    :func:`collect_strategy_mix_grid` afterward on the same ``explorer`` (already navigated).
    """

    legal_actions: list[int]
    action_order: list[int]
    mix: np.ndarray  # shape (13, 13, n_actions), NaN where no data
    counts: np.ndarray  # shape (13, 13), number of unordered pairs per cell (same as unweighted)
    cell_height_13x13: np.ndarray  # shape (13, 13), mean path weight per cell
    path_prob_1326: np.ndarray  # shape (1326,), raw product along path
    hits: int
    misses: int


def unordered_pair_index(c1: int, c2: int) -> int:
    """Map an unordered hole pair to ``0 .. 1325`` (lexicographic on sorted card indices)."""
    if c1 > c2:
        c1, c2 = c2, c1
    return c1 * (103 - c1) // 2 + c2 - c1 - 1


def index_to_unordered_pair(idx: int) -> tuple[int, int]:
    """Inverse of :func:`unordered_pair_index` (``idx`` in ``0 .. 1325``)."""
    if not (0 <= idx < 1326):
        raise ValueError(f"pair index must be in 0..1325, got {idx}")
    rem = idx
    for c1 in range(52):
        n = 51 - c1
        if rem < n:
            c2 = c1 + 1 + rem
            return c1, c2
        rem -= n
    raise RuntimeError("unreachable")


def iter_unordered_pairs() -> Iterable[tuple[int, int]]:
    """Yield all ``C(52,2)`` pairs ``(c1, c2)`` with ``c1 < c2`` in fixed order."""
    for c1 in range(52):
        for c2 in range(c1 + 1, 52):
            yield c1, c2


def build_infoset_key_single_hero(
    factory: sp.ClusterCardsKeyFactory,
    rc: sp.RoundCards,
    stage: sp.Stage,
    action_key: sp.HashActionKey,
) -> sp.ClusterInfosetKey:
    cards_key = factory.create_cards_key(rc, stage, 0)
    return sp.ClusterInfosetKey(cards_key, action_key)


def try_build_infoset_key_single_hero(
    factory: sp.ClusterCardsKeyFactory,
    rc: sp.RoundCards,
    stage: sp.Stage,
    action_key: sp.HashActionKey,
) -> sp.ClusterInfosetKey | None:
    """
    Like :func:`build_infoset_key_single_hero`, but returns ``None`` when the loaded cluster map
    has no entry for the canonical card encoding (C++ ``unordered_map::at`` is exposed as
    :exc:`IndexError` / :exc:`KeyError` by pybind).
    """
    try:
        return build_infoset_key_single_hero(factory, rc, stage, action_key)
    except (IndexError, KeyError):
        return None


def _expected_community_len(stage: sp.Stage) -> int | None:
    return {
        sp.Stage.PREFLOP: 0,
        sp.Stage.FLOP: 3,
        sp.Stage.TURN: 4,
        sp.Stage.RIVER: 5,
    }.get(stage)


def _infer_board_from_explorer_for_stage(
    explorer: StrategyExplorer,
    stage: sp.Stage,
) -> list[int]:
    """
    Community cards for ``stage`` using the five-slot layout (flop = first 3, then turn, river).

    At a **Decision** node, reads from ``RoundNode.get_community_cards()`` (``round_cards``
    is often stale after tree navigation). Otherwise uses ``explorer.round_cards.get_community_board()``.
    """
    exp = _expected_community_len(stage)
    if exp is None:
        raise RuntimeError(f"stage {stage} not supported (need PREFLOP…RIVER)")
    if exp == 0:
        return []
    if explorer.node.get_type() == sp.GameNodeType.Decision:
        cc = [int(x) for x in explorer.node.get_community_cards()]
    else:
        cc = list(explorer.round_cards.get_community_board())
    ns = int(sp.CARD_NOT_SET)
    segment = cc[:exp] if len(cc) >= exp else cc
    b = [int(c) for c in segment if int(c) != ns]
    if len(b) != exp:
        raise ValueError(
            f"Community board length {len(b)} does not match stage {stage} (need {exp}). "
            "Pass board=[...] with that many card indices, or sync round_cards from the infoset."
        )
    return b


def action_key_from_regret_map_matching_flop_street(
    regret_map: Mapping[sp.ClusterInfosetKey, object],
    flop_street: Sequence[int],
) -> sp.HashActionKey | None:
    """
    Return a :class:`HashActionKey` from the checkpoint whose **flop** street (``get_action_history()[1]``)
    equals ``flop_street``. Training stores betting history on keys this way; using it for grid lookups
    keeps **preflop** (and hashed prefix) aligned with the regret file even when the live tree infoset
    differs.
    """
    want = list(flop_street)
    for k in regret_map:
        hist = k.action_key().get_action_history()
        if len(hist) < 2:
            continue
        if list(hist[1]) == want:
            return k.action_key()
    return None


def _resolve_board_for_stage(
    explorer: StrategyExplorer,
    board: Sequence[int] | None,
    stage: sp.Stage,
) -> list[int]:
    """Return community card indices for ``stage``; length must match street depth."""
    exp = _expected_community_len(stage)
    if exp is None:
        raise RuntimeError(
            f"collect_strategy_mix_grid: stage {stage} not supported (need PREFLOP…RIVER)"
        )
    if exp == 0:
        if board is not None and len(board) > 0:
            raise ValueError("preflop decision requires no community cards (omit board or use [])")
        return []
    if board is not None and len(board) > 0:
        b = [int(x) for x in board]
    else:
        b = _infer_board_from_explorer_for_stage(explorer, stage)
    if len(b) != exp:
        raise ValueError(
            f"Community board length {len(b)} does not match stage {stage} (need {exp}). "
            "Pass board=[...] with that many card indices, or set explorer.round_cards "
            "(flop / turn / river) before calling."
        )
    return b


def collect_strategy_mix_grid(
    explorer: StrategyExplorer,
    *,
    blocked: set[int] | None = None,
    board: Sequence[int] | None = None,
    action_key: sp.HashActionKey | None = None,
) -> StrategyMixGridResult:
    """
    At the current **decision** node, average regret-sum strategies over all hero hole pairs
    not overlapping ``blocked``, and aggregate by 13×13 chart cell.

    ``board`` must match ``explorer.node.get_current_stage()``: length 0 (preflop), 3, 4, or 5.
    If ``board`` is omitted or empty, community cards are inferred from the first ``exp`` slots
    of the five-slot layout, preferring the current decision node's infoset when available.
    ``blocked`` defaults to the community cards plus any
    extra dead cards you pass.

    If ``action_key`` is set, it is used for :class:`ClusterInfosetKey` lookups instead of
    ``HashActionKey.from_round_actions(infoset.get_action_history())`` — e.g. take it from a
    matching checkpoint key via :func:`action_key_from_regret_map_matching_flop_street` so
    **preflop** matches the serialized regret map.

    Hands whose canonical cards are missing from the **cluster map** (or missing regret data)
    are skipped like a regret miss — they do not crash the run.

    **Why many misses even after millions of MCCFR iterations:** each iteration updates regrets
    for infosets **visited on that traversal**, not for every possible hero hole-card combination.
    The grid enumerates ~``C(49,2)`` concrete pairs at this flop; many map to cluster keys that
    were **never reached** in training, so the checkpoint has no row for that key. Use
    ``misses_cluster_key`` / ``misses_no_regret`` / ``misses_len_mismatch`` to see which case
    dominates.
    """
    if explorer.node.get_type() != sp.GameNodeType.Decision:
        raise RuntimeError("collect_strategy_mix_grid requires a decision node")
    if explorer.regret_map is None:
        raise RuntimeError("load a regret checkpoint on StrategyExplorer first")

    stage = explorer.node.get_current_stage()
    board_list = _resolve_board_for_stage(explorer, board, stage)
    blocked_set = set(blocked) if blocked is not None else set()
    blocked_set |= set(board_list)

    info = explorer.node.get_current_player_infoset()
    if action_key is None:
        action_key = sp.HashActionKey.from_round_actions(info.get_action_history())
    legal = list(explorer.get_legal_actions())
    n_act = len(legal)

    action_order = sort_actions_cold_to_hot(legal)

    deck = [c for c in range(52) if c not in blocked_set]
    sums = np.zeros((13, 13, n_act), dtype=np.float64)
    counts = np.zeros((13, 13), dtype=np.int32)
    hits = 0
    misses = 0
    misses_cluster_key = 0
    misses_no_regret = 0
    misses_len_mismatch = 0

    rc = sp.RoundCards(1)
    factory = explorer.cluster_cards_key_factory
    rmap = explorer.regret_map

    for i in range(len(deck)):
        for j in range(i + 1, len(deck)):
            c1, c2 = deck[i], deck[j]
            fill_single_player_round_cards(rc, (c1, c2), board_list)
            key = try_build_infoset_key_single_hero(factory, rc, stage, action_key)
            if key is None:
                misses += 1
                misses_cluster_key += 1
                continue
            rd = rmap.get(key)
            if rd is None:
                misses += 1
                misses_no_regret += 1
                continue
            probs = list(rd.get_regret_sum_strategy())
            if len(probs) != n_act:
                misses += 1
                misses_len_mismatch += 1
                continue
            hits += 1
            ci, cj = chart_cell_indices(c1, c2)
            sums[ci, cj] += probs
            counts[ci, cj] += 1

    mix = np.full((13, 13, n_act), np.nan, dtype=np.float64)
    for i in range(13):
        for j in range(13):
            if counts[i, j] > 0:
                mix[i, j] = sums[i, j] / counts[i, j]

    return StrategyMixGridResult(
        legal_actions=legal,
        action_order=action_order,
        mix=mix,
        counts=counts,
        hits=hits,
        misses=misses,
        misses_cluster_key=misses_cluster_key,
        misses_no_regret=misses_no_regret,
        misses_len_mismatch=misses_len_mismatch,
    )


def _multiply_path_weights_hero_action(
    explorer: StrategyExplorer,
    *,
    factory: sp.ClusterCardsKeyFactory,
    rmap: Mapping[sp.ClusterInfosetKey, object],
    rc: sp.RoundCards,
    path_prob_1326: np.ndarray,
    action_to_apply: int,
) -> None:
    """
    At the current hero decision, multiply ``path_prob_1326[k]`` by ``σ(a|h)`` for recorded
    action ``action_to_apply``. Any regret miss or strategy length mismatch zeros that combo.
    """
    explorer.collapse_chance()
    if explorer.node.get_type() != sp.GameNodeType.Decision:
        return
    stage = explorer.node.get_current_stage()
    info = explorer.node.get_current_player_infoset()
    try:
        board_list = _infer_board_from_explorer_for_stage(explorer, stage)
    except ValueError:
        path_prob_1326[:] = 0.0
        return
    action_key = sp.HashActionKey.from_round_actions(info.get_action_history())
    legal = list(explorer.get_legal_actions())
    n_act = len(legal)
    try:
        ai = legal.index(action_to_apply)
    except ValueError:
        path_prob_1326[:] = 0.0
        return

    for c1, c2 in iter_unordered_pairs():
        k = unordered_pair_index(c1, c2)
        if path_prob_1326[k] == 0.0:
            continue
        fill_single_player_round_cards(rc, (c1, c2), board_list)
        key = try_build_infoset_key_single_hero(factory, rc, stage, action_key)
        if key is None:
            path_prob_1326[k] = 0.0
            continue
        rd = rmap.get(key)
        if rd is None:
            path_prob_1326[k] = 0.0
            continue
        probs = list(rd.get_regret_sum_strategy())
        if len(probs) != n_act:
            path_prob_1326[k] = 0.0
            continue
        path_prob_1326[k] *= float(probs[ai])


def replay_path_multiply_path_prob_1326(
    explorer: StrategyExplorer,
    path_streets: Sequence[Sequence[int]],
    *,
    hero_player: int = 0,
) -> np.ndarray:
    """
    Reset the explorer, replay ``path_streets`` like :func:`navigate_action_history`, and
    return ``path_prob_1326`` (product of hero CFR probabilities along the line).

    **Side effect:** mutates ``explorer`` (same as ``navigate_action_history``): position and
    node pointer end at the line after the last applied action, with chance collapsed after
    each street.

    ``path_streets`` is a sequence of per-street betting action lists (preflop street 0, flop 1,
    …), matching :func:`navigate_action_history` / ``HashActionKey`` round-action layout.
    """
    if explorer.regret_map is None:
        raise RuntimeError("load a regret checkpoint on StrategyExplorer first")
    path_prob_1326 = np.ones(1326, dtype=np.float64)
    factory = explorer.cluster_cards_key_factory
    rmap = explorer.regret_map
    rc = sp.RoundCards(1)

    explorer.reset_to_root()
    explorer.collapse_chance()
    for street in path_streets:
        for a in street:
            explorer.collapse_chance()
            node = explorer.node
            t = node.get_type()
            if t == sp.GameNodeType.Terminal:
                path_prob_1326[:] = 0.0
                return path_prob_1326
            if t != sp.GameNodeType.Decision:
                raise RuntimeError(
                    f"replay_path: expected Decision before applying action {a}, got {t}"
                )
            if node.get_current_player() == hero_player:
                _multiply_path_weights_hero_action(
                    explorer,
                    factory=factory,
                    rmap=rmap,
                    rc=rc,
                    path_prob_1326=path_prob_1326,
                    action_to_apply=a,
                )
            explorer.apply_action(a)
        explorer.collapse_chance()

    return path_prob_1326


def collect_weighted_strategy_mix_grid(
    explorer: StrategyExplorer,
    path_streets: Sequence[Sequence[int]],
    *,
    hero_player: int = 0,
    blocked: set[int] | None = None,
    board: Sequence[int] | None = None,
) -> WeightedStrategyMixGridResult:
    """
    Navigate ``path_streets`` from the root (see :func:`navigate_action_history`), then at the
    final **decision** node aggregate a range-weighted strategy grid.

    **Explorer mutation:** resets and replays the full line; ends on the same node as
    ``navigate_action_history(explorer, path_streets)`` followed by ``collapse_chance()``.

    Per combo ``k``, ``path_prob_1326[k]`` is the product of hero CFR probabilities along the
    path (strict: any miss on path zeros that combo). Hands overlapping the final board or
    ``blocked`` start at weight 0.

    Cell bar height is the mean of ``path_prob_1326`` over all unordered pairs in the cell.
    Mix color weights use ``Σ w_h σ(a|h) / Σ w_h`` over combos in the cell with valid final
    regret data (same miss semantics as :func:`collect_strategy_mix_grid` for ``σ``).
    """
    if explorer.regret_map is None:
        raise RuntimeError("load a regret checkpoint on StrategyExplorer first")

    path_prob_1326 = replay_path_multiply_path_prob_1326(
        explorer, path_streets, hero_player=hero_player
    )

    if explorer.node.get_type() != sp.GameNodeType.Decision:
        raise RuntimeError("collect_weighted_strategy_mix_grid requires a decision node at path end")

    stage = explorer.node.get_current_stage()
    board_list = _resolve_board_for_stage(explorer, board, stage)
    blocked_set = set(blocked) if blocked is not None else set()
    blocked_set |= set(board_list)

    dead = blocked_set
    for c1, c2 in iter_unordered_pairs():
        k = unordered_pair_index(c1, c2)
        if c1 in dead or c2 in dead:
            path_prob_1326[k] = 0.0

    info = explorer.node.get_current_player_infoset()
    action_key = sp.HashActionKey.from_round_actions(info.get_action_history())
    legal = list(explorer.get_legal_actions())
    n_act = len(legal)
    action_order = sort_actions_cold_to_hot(legal)

    sums = np.zeros((13, 13, n_act), dtype=np.float64)
    w_den = np.zeros((13, 13), dtype=np.float64)
    height_sum = np.zeros((13, 13), dtype=np.float64)
    counts = np.zeros((13, 13), dtype=np.int32)
    hits = 0
    misses = 0

    rc = sp.RoundCards(1)
    factory = explorer.cluster_cards_key_factory
    rmap = explorer.regret_map

    for c1, c2 in iter_unordered_pairs():
        k = unordered_pair_index(c1, c2)
        w_h = float(path_prob_1326[k])
        ci, cj = chart_cell_indices(c1, c2)
        counts[ci, cj] += 1
        height_sum[ci, cj] += w_h

        fill_single_player_round_cards(rc, (c1, c2), board_list)
        key = try_build_infoset_key_single_hero(factory, rc, stage, action_key)
        if key is None:
            misses += 1
            continue
        rd = rmap.get(key)
        if rd is None:
            misses += 1
            continue
        probs = list(rd.get_regret_sum_strategy())
        if len(probs) != n_act:
            misses += 1
            continue
        hits += 1
        pvec = np.asarray(probs, dtype=np.float64)
        sums[ci, cj] += w_h * pvec
        w_den[ci, cj] += w_h

    mix = np.full((13, 13, n_act), np.nan, dtype=np.float64)
    cell_height_13x13 = np.zeros((13, 13), dtype=np.float64)
    for i in range(13):
        for j in range(13):
            if counts[i, j] > 0:
                cell_height_13x13[i, j] = height_sum[i, j] / float(counts[i, j])
            if w_den[i, j] > 0:
                mix[i, j] = sums[i, j] / w_den[i, j]

    return WeightedStrategyMixGridResult(
        legal_actions=legal,
        action_order=action_order,
        mix=mix,
        counts=counts,
        cell_height_13x13=cell_height_13x13,
        path_prob_1326=path_prob_1326,
        hits=hits,
        misses=misses,
    )


# Fold / check: fixed hues so they read consistently across spots.
_FOLD_RGBA = (0.55, 0.78, 0.95, 1.0)  # light blue
_CHECK_RGBA = (0.28, 0.62, 0.28, 1.0)  # green (check/call)


def discrete_action_colors(
    ordered_actions: Sequence[int],
    cmap_name: str = "YlOrRd",
) -> dict[int, tuple[float, float, float, float]]:
    """
    Map each legal action id to an RGBA.

    **Fixed:** fold ``-1`` → light blue; check/call ``0`` → green.

    **Raises:** positive chip ids share ``cmap_name`` (cold→hot by size). Only those
    actions are spread on the colormap so fold/check do not consume the cold end.
    """
    cmap = plt.get_cmap(cmap_name)
    chips = [a for a in ordered_actions if a > 0]
    m = len(chips)
    out: dict[int, tuple[float, float, float, float]] = {}
    for a in ordered_actions:
        if a == -1:
            out[a] = _FOLD_RGBA
        elif a == 0:
            out[a] = _CHECK_RGBA
        else:
            k = chips.index(a)
            if m == 1:
                t = 0.5
            else:
                t = 0.06 + (k / (m - 1)) * 0.94
            out[a] = cmap(t)
    return out


def _strategy_mix_legend_labels(
    order: Sequence[int],
    big_blind_chips: int | float | None,
) -> tuple[list[str], str]:
    """Return (legend strings, legend title). ``big_blind_chips`` is chip value of one BB."""
    if big_blind_chips is None or not float(big_blind_chips) > 0:
        return [str(a) for a in order], "action id"
    bb = float(big_blind_chips)
    labels: list[str] = []
    for a in order:
        if a == -1:
            labels.append("fold")
        elif a == 0:
            labels.append("check")
        else:
            labels.append(f"{a / bb:g} bb")
    return labels, "action"


def plot_strategy_mix_grid(
    result: StrategyMixGridResult | WeightedStrategyMixGridResult,
    *,
    title: str | None = None,
    suptitle: str | None = None,
    suptitle_fontsize: float = 22,
    player_label: str | None = None,
    cell_height_13x13: np.ndarray | None = None,
    scale_bar_heights: bool = True,
    empty_color: tuple[float, float, float] = (0.75, 0.75, 0.75),
    cmap_name: str = "YlOrRd",
    figsize: tuple[float, float] = (10, 10),
    cell_gap: float = 0.06,
    ax: plt.Axes | None = None,
    big_blind_chips: int | float | None = None,
) -> tuple[Figure, plt.Axes]:
    """
    Draw a 13×13 grid: each cell stacks colored bands **horizontally** (strategy mix left→right:
    largest bet/raise on the left, then smaller bets, then check, then fold).

    Top-left is AA; bottom-right is 22; suited upper triangle; offsuit lower triangle.
    ``cell_gap`` is extra space between cells (in the same units as one cell width = 1).

    For :class:`WeightedStrategyMixGridResult`, vertical bar height defaults to the cell’s
    mean path weight (``cell_height_13x13``), normalized by the largest nonempty cell; pass
    ``scale_bar_heights=False`` for uniform full-height bars.

    Colored bands are **bottom-anchored** within each cell (the empty margin sits above the bar).

    Pass ``ax`` to draw into an existing axes (e.g. ``fig.subplots(1, 2)`` for two charts).

    Pass ``big_blind_chips`` (chip size of one big blind from ``RoundNode.get_big_blind_value()``)
    to show fold/check and positive chip actions in the legend as ``bb`` instead of raw ids.
    """
    legal = result.legal_actions
    order = result.action_order
    # Left→right: hot (large bets) … cold (small bets) … check … fold; colormap still uses `order`.
    display_order = list(reversed(order))
    colors = discrete_action_colors(order, cmap_name=cmap_name)
    idx_in_legal = {a: i for i, a in enumerate(legal)}

    heights: np.ndarray | None = cell_height_13x13
    if heights is None and isinstance(result, WeightedStrategyMixGridResult):
        heights = result.cell_height_13x13
    if not scale_bar_heights:
        heights = None

    pitch = 1.0 + cell_gap
    n = 13
    extent = n * pitch - cell_gap

    h_max = 1.0
    if heights is not None:
        mask = result.counts > 0
        if np.any(mask):
            hm = np.nanmax(heights[mask])
            if np.isfinite(hm) and hm > 0:
                h_max = float(hm)

    own_axes = ax is None
    if ax is None:
        fig, ax = plt.subplots(figsize=figsize)
        if suptitle:
            fig.suptitle(suptitle, fontsize=suptitle_fontsize, fontweight="bold", y=1.02)
    else:
        fig = ax.figure

    ax.set_xlim(0, extent)
    ax.set_ylim(0, extent)
    ax.set_aspect("equal")
    ax.invert_yaxis()

    for i in range(n):
        for j in range(n):
            x0 = float(j) * pitch
            y0 = float(i) * pitch
            if result.counts[i, j] == 0:
                ax.add_patch(
                    Rectangle(
                        (x0, y0),
                        1.0,
                        1.0,
                        facecolor=empty_color,
                        edgecolor="0.4",
                        linewidth=0.3,
                    )
                )
                continue
            if heights is not None:
                bar_h = float(heights[i, j]) / h_max
                if not np.isfinite(bar_h) or bar_h <= 0:
                    ax.add_patch(
                        Rectangle(
                            (x0, y0),
                            1.0,
                            1.0,
                            facecolor=empty_color,
                            edgecolor="0.4",
                            linewidth=0.3,
                        )
                    )
                    continue
            else:
                bar_h = 1.0
            # Bottom of cell in data y is y0+1 (y increases downward after invert_yaxis).
            # Anchor colored bands on that edge: rectangle bottom-left y = y0 + 1 - bar_h.
            y_bar = y0 + 1.0 - bar_h
            x_cur = x0
            for a in display_order:
                li = idx_in_legal[a]
                p = result.mix[i, j, li]
                if np.isnan(p) or p <= 0:
                    continue
                w = float(p)
                ax.add_patch(
                    Rectangle(
                        (x_cur, y_bar),
                        w,
                        bar_h,
                        facecolor=colors[a],
                        edgecolor="none",
                    )
                )
                x_cur += w
            ax.add_patch(
                Rectangle(
                    (x0, y0),
                    1.0,
                    1.0,
                    facecolor="none",
                    edgecolor="0.4",
                    linewidth=0.3,
                )
            )

    tick_centers = np.arange(n) * pitch + 0.5
    ax.set_xticks(tick_centers)
    ax.set_yticks(tick_centers)
    ax.set_xticklabels(list(reversed(RANK_LABELS)))
    ax.set_yticklabels(list(reversed(RANK_LABELS)))
    ax.tick_params(axis="both", labelsize=8)

    handles = [
        plt.Rectangle((0, 0), 1, 1, facecolor=colors[a], edgecolor="0.3")
        for a in display_order
    ]
    legend_labels, legend_title = _strategy_mix_legend_labels(display_order, big_blind_chips)
    ax.legend(
        handles,
        legend_labels,
        loc="upper left",
        bbox_to_anchor=(1.02, 1.0),
        fontsize=8,
        title=legend_title,
    )

    title_lines: list[str] = []
    if player_label:
        title_lines.append(player_label)
    if title:
        title_lines.append(title)
    if title_lines:
        ax.set_title("\n".join(title_lines))
    ax.set_xlabel("second card rank (→ suited upper triangle)")
    ax.set_ylabel("first card rank (↓)")
    if own_axes:
        if suptitle:
            plt.tight_layout(rect=[0, 0, 1, 0.96])
        else:
            plt.tight_layout()
    return fig, ax


@dataclass
class RangeWeightedStrategyMixPlot:
    """
    Convenience wrapper: run :func:`collect_weighted_strategy_mix_grid` and expose
    ``path_prob_1326`` plus plotting via :func:`plot_strategy_mix_grid`.
    """

    explorer: StrategyExplorer
    path_streets: Sequence[Sequence[int]]
    hero_player: int = 0
    blocked: set[int] | None = None
    board: Sequence[int] | None = None

    def compute(self) -> WeightedStrategyMixGridResult:
        return collect_weighted_strategy_mix_grid(
            self.explorer,
            self.path_streets,
            hero_player=self.hero_player,
            blocked=self.blocked,
            board=self.board,
        )

    def plot(
        self,
        *,
        title: str | None = None,
        suptitle: str | None = None,
        player_label: str | None = None,
        **kwargs: Any,
    ) -> tuple[Figure, plt.Axes]:
        res = self.compute()
        return plot_strategy_mix_grid(
            res,
            title=title,
            suptitle=suptitle,
            player_label=player_label,
            **kwargs,
        )


def navigate_apply_street_actions(
    explorer: StrategyExplorer,
    street_actions: Iterable[int],
) -> None:
    """Apply each action id on the current node, then collapse chance nodes."""
    for a in street_actions:
        explorer.apply_action(a)
    explorer.collapse_chance()


def first_preflop_only_infoset_key(
    regret_map: Mapping[sp.ClusterInfosetKey, object],
) -> sp.ClusterInfosetKey | None:
    """Return any key whose betting line is only preflop (empty flop–river streets)."""
    for k in regret_map:
        h = k.action_key().get_action_history()
        if len(h) == 4 and h[1] == [] and h[2] == [] and h[3] == []:
            return k
    return None


def navigate_action_history(
    explorer: StrategyExplorer,
    streets: Sequence[Sequence[int]],
) -> None:
    """
    Reset to root, collapse to decision, then apply each street’s actions in order.

    ``streets`` (also called ``path_streets`` elsewhere) is one list per betting round
    (preflop, flop, turn, river): each inner list is the sequence of **action ids** played on
    that street, in order. Same layout as :func:`collect_weighted_strategy_mix_grid` /
    :func:`replay_path_multiply_path_prob_1326`.

    After each street’s actions, runs `collapse_chance()` (deal next street).

    **Explorer mutation:** updates ``explorer``’s node (and implied line); callers that need a
    fresh tree line should ``reset_to_root()`` again before other navigation.
    """
    explorer.reset_to_root()
    explorer.collapse_chance()
    for street in streets:
        navigate_apply_street_actions(explorer, street)
