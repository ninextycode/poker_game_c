"""Navigate a hollow-game `RoundNode`, build `ClusterInfosetKey`, and read CFR strategies from checkpoints."""

from __future__ import annotations

import logging
import time
from dataclasses import dataclass
from pathlib import Path
from typing import Callable, Iterator, Literal

import solver_py as sp

_LOG = logging.getLogger(__name__)
if not _LOG.handlers:
    _LOG.addHandler(logging.NullHandler())


def load_regret_checkpoint(path: str | Path) -> dict:
    """Load `regret_data_*.bin` written by `SerializationUtils::serializeInfoSetRegretMap`."""
    return sp.SerializationUtils.deserialize_infoset_regret_map(str(path))


def _file_size_bytes(path: str | Path) -> int | None:
    try:
        return Path(path).expanduser().resolve().stat().st_size
    except OSError:
        return None


def load_game_from_tree_header(tree_bin_path: str | Path) -> tuple[sp.GameHeader, sp.ActionIdAsChipsMapper, sp.RoundNode]:
    """Read header only (no tree nodes) and construct a fresh root `RoundNode`."""
    header = sp.SerializationUtils.read_game_header(str(tree_bin_path))
    mapper = sp.ActionIdAsChipsMapper(header.bet_size_rules)
    root = sp.RoundNode(float(header.starting_stack_bb), header.n_players, mapper)
    return header, mapper, root


def collapse_chance_nodes(node: sp.RoundNode) -> sp.RoundNode:
    """Skip chance nodes using the first legal outcome (matches `HollowTreeBuilder`)."""
    n = node
    while n.get_type() == sp.GameNodeType.Chance:
        actions = n.get_legal_actions()
        if not actions:
            raise RuntimeError("Chance node with no legal actions")
        n = n.apply_action_limit_chances(actions[0])
    return n


def canonical_form_cards_from_infoset(info: sp.RoundInfoSet) -> list[int]:
    """Return canonical card bytes for the current infoset (wrapper over C++ `get_canonical_form_cards`)."""
    return list(info.get_canonical_form_cards())


def assign_full_board(
    rc: sp.RoundCards,
    player_hands: list[list[int]],
    flop_three: list[int],
    turn_card: int,
    river_card: int,
) -> None:
    """
    Set hole cards and full board in one shot.

    ``RoundCards`` requires: hands before flop, and you cannot change hands after the flop is
    set. This uses ``update_cards``, which resets and applies the full state (safe on re-run).
    """
    if len(flop_three) != 3:
        raise ValueError("flop_three must have length 3")
    community_five = list(flop_three) + [turn_card, river_card]
    rc.update_cards(player_hands, community_five)


@dataclass
class LabeledStrategy:
    """Regret-matching strategy at a decision node, aligned with `get_legal_actions()` order."""

    legal_actions: list[int]
    probabilities: list[float]

    def as_pairs(self) -> list[tuple[int, float]]:
        return list(zip(self.legal_actions, self.probabilities))


class StrategyExplorer:
    """
    Hold a `RoundNode` line, `RoundCards`, cluster factory, and optional regret map.

    Actions are advanced with `apply_action_limit_chances`. To query the solver, be on a
    **decision** node, set `round_cards` to your scenario, then call `lookup_strategy`.

    Pass ``logger`` (e.g. ``logging.getLogger(__name__)`` with level DEBUG) to log data loading,
    infoset key construction, and regret lookup; if omitted, the module logger ``hollow_explore``
    is used (configure level INFO for load milestones, DEBUG for key details).
    """

    def __init__(
        self,
        tree_bin_path: str | Path,
        cluster_data_dir: str | Path,
        regret_checkpoint_path: str | Path | None = None,
        *,
        logger: logging.Logger | None = None,
    ) -> None:
        self._logger = logger if logger is not None else _LOG
        tree_bin_path = Path(tree_bin_path)
        cluster_data_dir = Path(cluster_data_dir)

        t0 = time.perf_counter()
        hdr_sz = _file_size_bytes(tree_bin_path)
        self._logger.info(
            "Loading game tree header: %s (%s bytes)",
            tree_bin_path,
            hdr_sz if hdr_sz is not None else "unknown",
        )
        self._header, _mapper, self._root = load_game_from_tree_header(tree_bin_path)
        self._node = self._root
        self._logger.info(
            "Game header done in %.3fs — n_players=%s starting_stack_bb=%s",
            time.perf_counter() - t0,
            self._header.n_players,
            self._header.starting_stack_bb,
        )

        t1 = time.perf_counter()
        self._logger.info("Loading cluster maps from directory: %s", cluster_data_dir)
        self._cluster_map = sp.CardsClusterMap(str(cluster_data_dir))
        self._factory = sp.ClusterCardsKeyFactory(self._cluster_map)
        self._logger.info(
            "Cluster maps loaded in %.3fs — n_clusters preflop=%s flop=%s turn=%s river=%s",
            time.perf_counter() - t1,
            self._cluster_map.get_n_clusters(sp.Stage.PREFLOP),
            self._cluster_map.get_n_clusters(sp.Stage.FLOP),
            self._cluster_map.get_n_clusters(sp.Stage.TURN),
            self._cluster_map.get_n_clusters(sp.Stage.RIVER),
        )

        self._cards = sp.RoundCards(self._header.n_players)
        self._regret: dict | None = None
        if regret_checkpoint_path is not None:
            self.load_regret_checkpoint(regret_checkpoint_path)
        else:
            self._logger.info("No regret checkpoint path; call load_regret_checkpoint() later")

    @property
    def header(self) -> sp.GameHeader:
        return self._header

    @property
    def round_cards(self) -> sp.RoundCards:
        return self._cards

    @round_cards.setter
    def round_cards(self, rc: sp.RoundCards) -> None:
        self._cards = rc

    @property
    def node(self) -> sp.RoundNode:
        return self._node

    @property
    def regret_map(self) -> dict | None:
        return self._regret

    @property
    def cluster_cards_key_factory(self) -> sp.ClusterCardsKeyFactory:
        """Build `CardsClusterKey` from `RoundCards` + stage (used for strategy grids, etc.)."""
        return self._factory

    def load_regret_checkpoint(self, path: str | Path) -> None:
        path = Path(path)
        ck_sz = _file_size_bytes(path)
        self._logger.info(
            "Loading regret checkpoint: %s (%s bytes)",
            path,
            ck_sz if ck_sz is not None else "unknown",
        )
        t0 = time.perf_counter()
        self._regret = load_regret_checkpoint(path)
        self._logger.info(
            "Regret checkpoint loaded in %.3fs — infosets=%s",
            time.perf_counter() - t0,
            len(self._regret),
        )

    def reset_to_root(self) -> StrategyExplorer:
        self._node = self._root
        return self

    def collapse_chance(self) -> StrategyExplorer:
        self._node = collapse_chance_nodes(self._node)
        return self

    def apply_action(self, action_id: int) -> StrategyExplorer:
        self._node = self._node.apply_action_limit_chances(action_id)
        return self

    def apply_stage_bets(self, bets: list[int], limit_chances: bool = False) -> StrategyExplorer:
        """Apply a full betting round in one shot (matches ``RoundNode::applyStageBets``)."""
        self._node = self._node.apply_stage_bets(bets, limit_chances)
        return self

    def apply_actions(self, action_ids: Iterator[int]) -> StrategyExplorer:
        for a in action_ids:
            self.apply_action(a)
        return self

    def get_legal_actions(self) -> list[int]:
        """Legal action ids at the current node (same order as ``lookup_strategy`` / ``RoundNode``).

        Convention: ``-1`` is fold; choosing it ends the hand in a ``Terminal`` node.
        """
        return list(self._node.get_legal_actions())

    def build_infoset_key(self) -> sp.ClusterInfosetKey:
        """Build the key for the current **decision** node and current `round_cards`."""
        if self._node.get_type() != sp.GameNodeType.Decision:
            raise RuntimeError("build_infoset_key requires a decision node (call collapse_chance / apply betting actions)")
        info = self._node.get_current_player_infoset()
        action_history = info.get_action_history()
        action_key = sp.HashActionKey.from_round_actions(action_history)
        stage = self._node.get_current_stage()
        player = self._node.get_current_player()
        cards_key = self._factory.create_cards_key(self._cards, stage, player)
        key = sp.ClusterInfosetKey(cards_key, action_key)

        self._logger.debug("build_infoset_key")
        self._logger.debug(
            "  node_type=%s stage=%s current_player=%s",
            self._node.get_type(),
            stage,
            player,
        )
        self._logger.debug("  action_history (4 streets): %s", action_history)
        self._logger.debug("  HashActionKey.get_hash()=%s", action_key.get_hash())
        self._logger.debug("  CardsClusterKey clusters (repr): %r", cards_key)
        self._logger.debug("  CardsClusterKey.get_hash()=%s", cards_key.get_hash())
        self._logger.debug("  ClusterInfosetKey.get_hash()=%s", key.get_hash())
        try:
            j = info.to_json_string()
            self._logger.debug("  infoset JSON: %s", j)
        except Exception as exc:  # noqa: BLE001
            self._logger.debug("  infoset JSON: <unavailable %s>", exc)

        return key

    def lookup_regret_data(self) -> sp.RegretData | None:
        if self._regret is None:
            self._logger.debug("lookup_regret_data: no regret map loaded")
            return None
        key = self.build_infoset_key()
        rd = self._regret.get(key)
        self._logger.debug(
            "lookup_regret_data: regret_map size=%s key_in_map=%s",
            len(self._regret),
            rd is not None,
        )
        if rd is None and len(self._regret) > 0:
            sample = next(iter(self._regret.keys()))
            self._logger.debug(
                "  sample other key ClusterInfosetKey.get_hash()=%s",
                sample.get_hash(),
            )
        return rd

    def lookup_strategy(self) -> LabeledStrategy:
        """Regret-sum strategy aligned with `get_legal_actions()` indices."""
        if self._node.get_type() != sp.GameNodeType.Decision:
            raise RuntimeError("lookup_strategy requires a decision node")
        rd = self.lookup_regret_data()
        legal = list(self._node.get_legal_actions())
        self._logger.debug("lookup_strategy: legal_actions=%s", legal)
        if rd is None:
            self._logger.debug(
                "lookup_strategy: miss — no RegretData for built ClusterInfosetKey")
            raise KeyError("No regret entry for current ClusterInfosetKey (check cards, clusters, rules, or path)")
        probs = list(rd.get_regret_sum_strategy())
        if len(probs) != len(legal):
            self._logger.debug(
                "mismatch: len(regret_sum_strategy)=%s len(legal_actions)=%s",
                len(probs),
                len(legal),
            )
            raise RuntimeError(
                f"Regret vector length {len(probs)} != legal actions {len(legal)}"
            )
        return LabeledStrategy(legal_actions=legal, probabilities=probs)


def peek_position(explorer: StrategyExplorer) -> dict:
    """
    Collapse chance nodes, then describe the current node.

    Use this **before** each betting or deal action: inspect ``legal_actions``, pick an id,
    then call `apply_if_legal`. This is the intended way to explore lines without a greedy
    walk (e.g. always ``min`` → all checks).

    Returns a dict with ``type`` ``"Decision"``, ``"Chance"``, or ``"Terminal"``, plus
    ``legal_actions`` where applicable (``-1`` = fold).
    """
    explorer.collapse_chance()
    n = explorer.node
    t = n.get_type()
    if t == sp.GameNodeType.Terminal:
        return {"type": "Terminal"}
    if t == sp.GameNodeType.Chance:
        la = list(n.get_legal_actions())
        return {
            "type": "Chance",
            "stage": n.get_current_stage(),
            "action_type": n.get_action_type(),
            "legal_actions": la,
            "n_outcomes": len(la),
        }
    if t == sp.GameNodeType.Decision:
        return {
            "type": "Decision",
            "stage": n.get_current_stage(),
            "current_player": n.get_current_player(),
            "legal_actions": list(n.get_legal_actions()),
        }
    raise RuntimeError(f"unexpected node type {t}")


def apply_if_legal(explorer: StrategyExplorer, action_id: int) -> dict:
    """
    Apply ``action_id`` only if it appears in `get_legal_actions()` at the current node
    (after collapsing chance). Returns `peek_position` after the transition.
    """
    explorer.collapse_chance()
    legal = explorer.get_legal_actions()
    if action_id not in legal:
        raise ValueError(
            f"action_id {action_id} not in legal_actions {legal} "
            f"(stage={explorer.node.get_current_stage()}, type={explorer.node.get_type()})"
        )
    explorer.apply_action(action_id)
    return peek_position(explorer)


def small_bet_chip_action(legal: list[int]) -> int:
    """Smallest positive chip id (min open / small bet)."""
    chips = sorted({a for a in legal if a > 0})
    if not chips:
        raise ValueError("no positive chip actions in legal_actions")
    return chips[0]


def large_raise_chip_action(legal: list[int]) -> int:
    """
    Pick a **large** raise amount from ``legal_actions``: the **second-largest** positive
    chip id when several sizes exist (e.g. ``[-1, 500, 2500, 11500]`` → ``2500`` before
    the jam ``11500``). If only one raise size exists, use that.
    """
    chips = sorted({a for a in legal if a > 0})
    if not chips:
        raise ValueError("no positive chip actions in legal_actions")
    if len(chips) >= 2:
        return chips[-2]
    return chips[-1]


def sync_round_cards_from_infoset(explorer: StrategyExplorer) -> None:
    """
    Copy community cards from the current **decision** node's infoset into ``explorer.round_cards``
    (padded to five with ``CARD_NOT_SET``) so ``collect_strategy_mix_grid`` / cluster keys
    match the tree line after chance deals.
    """
    explorer.collapse_chance()
    if explorer.node.get_type() != sp.GameNodeType.Decision:
        raise RuntimeError("sync_round_cards_from_infoset requires a Decision node")
    cc = [int(x) for x in explorer.node.get_community_cards()]
    ns = int(sp.CARD_NOT_SET)
    comm5 = [ns, ns, ns, ns, ns]
    for i in range(min(len(cc), 5)):
        comm5[i] = cc[i]
    np = explorer.round_cards.get_number_of_players()
    rc = explorer.round_cards
    rc.reset()
    used = {c for c in comm5 if c != ns}
    hands: list[list[int]] = []
    for _ in range(np):
        a = next(i for i in range(52) if i not in used)
        used.add(a)
        b = next(i for i in range(52) if i not in used)
        used.add(b)
        hands.append([a, b])
    rc.update_cards(hands, comm5)


def navigate_hu_preflop_large_raise_bb_call(explorer: StrategyExplorer) -> dict:
    """
    Typical HU line: first preflop decision = large raise (see `large_raise_chip_action`),
    second = BB **call** (``0``). Then collapse chance until the next **Decision** (often
    first flop decision). Returns `peek_position` there.

    If your tree orders actions differently, use `peek_position` / `apply_if_legal` manually.
    """
    explorer.reset_to_root()
    p = peek_position(explorer)
    if p["type"] != "Decision":
        raise RuntimeError(f"expected Decision, got {p}")
    rid = large_raise_chip_action(p["legal_actions"])
    p = apply_if_legal(explorer, rid)
    if p["type"] != "Decision":
        raise RuntimeError(f"expected Decision after raise, got {p}")
    la = p["legal_actions"]
    if 0 not in la:
        raise ValueError(
            f"BB call (0) not in legal_actions {la}; adjust navigation for this tree"
        )
    apply_if_legal(explorer, 0)
    require_decision_node(explorer)
    return peek_position(explorer)


def require_decision_node(explorer: StrategyExplorer) -> None:
    """
    After ``collapse_chance()``, require a **Decision** node (for strategy lookup).

    Raises ``RuntimeError`` if the line ended at **Terminal** (e.g. checks through the river,
    showdown, or all-in runout) — there is no further betting decision.
    """
    explorer.collapse_chance()
    t = explorer.node.get_type()
    if t == sp.GameNodeType.Terminal:
        raise RuntimeError(
            "Current node is Terminal: the hand has no further betting decisions "
            "(e.g. checked to showdown). Shorten the walk, or use "
            "print_legal_walk(..., stop_when_preflop_complete=True) / "
            "stop_after_decision_nodes with count_decisions_only_in_stage=PREFLOP "
            "so you do not march through every street."
        )
    if t != sp.GameNodeType.Decision:
        raise RuntimeError(f"Expected Decision after collapse, got {t}")


def print_legal_walk(
    explorer: StrategyExplorer,
    *,
    max_steps: int = 60,
    decision_pick: Literal["min", "max", "first"] = "min",
    stop_after_decision_nodes: int | None = None,
    count_decisions_only_in_stage: sp.Stage | None = None,
    stop_when_preflop_complete: bool = False,
    fold_action_id: int = -1,
    skip_fold: bool = True,
    stream: Callable[[str], None] = print,
) -> list[int]:
    """
    Walk from the root: skip chance with the first legal outcome, and at each **Decision**
    pick one legal action so every applied id is valid for that node.

    Action id ``-1`` is **fold**; applying it sends the line to a **Terminal** node (hand
    over). Because of that, ``decision_pick=\"min\"`` would pick fold whenever it appears.
    By default ``skip_fold=True`` removes fold from the pool when any other action exists,
    so you can walk betting lines without instantly folding.

    Prints each transition (node type, stage, legal list or count). For **interactive**
    exploration (pick actions yourself), prefer `peek_position` / `apply_if_legal` in
    separate notebook cells instead of this greedy walk.

    If ``stop_after_decision_nodes`` is set, stop after that many counted **Decision**
    actions. If ``count_decisions_only_in_stage`` is set (e.g. ``Stage.PREFLOP``), only
    decisions on that street count.

    **Heads-up:** preflop often has only **two** betting decisions before the flop. If you
    set ``stop_after_decision_nodes=4`` with ``count_decisions_only_in_stage=PREFLOP``,
    that threshold is **never** reached, and the walk continues through flop → river until
    **Terminal** (e.g. checked showdown). Prefer ``stop_after_decision_nodes=2`` for a
    typical limped pot, or set ``stop_when_preflop_complete=True`` to stop as soon as the
    next node is **Chance** to deal the flop (preflop betting just finished).

    If ``stop_when_preflop_complete`` is True, after a **Decision** action, stop when the
    child node is **Chance** with action type **DEAL_FLOP** (flop not yet dealt).
    """
    out: list[int] = []
    emit = stream
    decisions_applied = 0

    def pool_for_pick(legal: list[int]) -> list[int]:
        if not skip_fold:
            return legal
        rest = [x for x in legal if x != fold_action_id]
        return rest if rest else legal

    def pick_action(legal: list[int]) -> int:
        if not legal:
            raise RuntimeError("Decision node with no legal actions")
        pool = pool_for_pick(legal)
        if decision_pick == "min":
            return min(pool)
        if decision_pick == "max":
            return max(pool)
        return pool[0]

    explorer.reset_to_root()
    for step in range(max_steps):
        explorer.collapse_chance()
        node = explorer.node
        t = node.get_type()
        if t == sp.GameNodeType.Terminal:
            emit(f"[{step}] Terminal")
            break
        if t == sp.GameNodeType.Chance:
            la = list(node.get_legal_actions())
            if not la:
                emit(f"[{step}] Chance — no legal actions")
                break
            a = la[0]
            emit(f"[{step}] Chance — taking first of {len(la)} outcomes (id={a})")
            explorer.apply_action(a)
            out.append(a)
            continue
        if t == sp.GameNodeType.Decision:
            la = list(node.get_legal_actions())
            stage = node.get_current_stage()
            pl = node.get_current_player()
            emit(
                f"[{step}] Decision stage={stage} player={pl} legal={la}"
            )
            a = pick_action(la)
            fold_note = ""
            if a == fold_action_id:
                fold_note = " (fold → Terminal)"
            emit(f"       -> apply {a}{fold_note}")
            explorer.apply_action(a)
            out.append(a)
            if stop_when_preflop_complete:
                nxt = explorer.node
                if (
                    nxt.get_type() == sp.GameNodeType.Chance
                    and nxt.get_action_type() == sp.RoundNodeActionType.DEAL_FLOP
                ):
                    emit("       -> stop (preflop complete; flop deal pending)")
                    break
            if count_decisions_only_in_stage is None or stage == count_decisions_only_in_stage:
                decisions_applied += 1
            if (
                stop_after_decision_nodes is not None
                and decisions_applied >= stop_after_decision_nodes
            ):
                break
            continue
        emit(f"[{step}] Unknown node type {t}")
        break
    return out


def encode_flop_chance_action(c0: int, c1: int, c2: int) -> int:
    """
    Encode three distinct flop cards as the ``DEAL_FLOP`` chance action id
    (same formula as ``encodeFlopChanceAction`` in ``hollow_mccfr_track_postflop.cpp``).
    """
    x = sorted((c0, c1, c2))
    return int(x[0]) * 52 * 52 + int(x[1]) * 52 + int(x[2])


def navigate_postflop_track_executable_line(
    explorer: StrategyExplorer,
    flop_three: list[int],
) -> None:
    """
    Walk the same **RoundNode** spine as ``hollow_mccfr_track_postflop.cpp`` after deals:

    - First legal ``DEAL_HAND`` per seat.
    - Preflop: ``apply_stage_bets([3*bb, -1, -1, -1, -1, 2*bb], limit_chances=True)``.
    - Flop: **only** legal ``DEAL_FLOP`` child (compressed tree; usually **not** your CLI board).

    ``flop_three`` is still required: use the **same three card indices** you freeze in the
    executable / ``CardSampler::freezeFlop``. The tree's infoset board can differ; always pass
    ``board=flop_three`` to ``strategy_mix_grid.collect_strategy_mix_grid`` so cluster keys
    match regret checkpoints (which use the frozen board in ``RoundCards``, not the
    ``RoundNode`` chance branch).

    Leaves ``explorer`` on the first **Decision** after the flop (after ``collapse_chance()``).
    """
    if len(flop_three) != 3:
        raise ValueError("flop_three must have length 3 (card indices 0..51)")
    explorer.reset_to_root()
    n_players = explorer.node.get_num_players()
    for _ in range(n_players):
        if explorer.node.get_type() != sp.GameNodeType.Chance:
            raise RuntimeError(
                f"expected Chance (deal hand), got {explorer.node.get_type()}"
            )
        if explorer.node.get_action_type() != sp.RoundNodeActionType.DEAL_HAND:
            raise RuntimeError(
                f"expected DEAL_HAND, got {explorer.node.get_action_type()}"
            )
        la = explorer.node.get_legal_actions()
        explorer.apply_action(la[0])

    bb = explorer.node.get_big_blind_value()
    open_3bb = 3 * bb
    call_2bb = 2 * bb
    preflop_bets = [open_3bb, -1, -1, -1, -1, call_2bb]
    explorer.apply_stage_bets(preflop_bets, True)

    if explorer.node.get_type() != sp.GameNodeType.Chance:
        raise RuntimeError(
            f"after preflop, expected Chance (deal flop), got {explorer.node.get_type()}"
        )
    if explorer.node.get_action_type() != sp.RoundNodeActionType.DEAL_FLOP:
        raise RuntimeError(
            f"expected DEAL_FLOP, got {explorer.node.get_action_type()}"
        )
    la_flop = explorer.node.get_legal_actions()
    if len(la_flop) != 1:
        raise RuntimeError(
            f"expected exactly one DEAL_FLOP action (limit_chances tree), got {len(la_flop)}"
        )
    explorer.apply_action(la_flop[0])
    explorer.collapse_chance()

