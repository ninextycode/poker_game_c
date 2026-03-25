"""Navigate a hollow-game `RoundNode`, build `ClusterInfosetKey`, and read CFR strategies from checkpoints."""

from __future__ import annotations

from dataclasses import dataclass
from pathlib import Path
from typing import Iterator

import solver_py as sp


def load_regret_checkpoint(path: str | Path) -> dict:
    """Load `regret_data_*.bin` written by `SerializationUtils::serializeInfoSetRegretMap`."""
    return sp.SerializationUtils.deserialize_infoset_regret_map(str(path))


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
    """Return canonical card bytes for the current infoset (wrapper over C++ `getCanonicalFormCards`)."""
    return list(info.get_canonical_form_cards())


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
    """

    def __init__(
        self,
        tree_bin_path: str | Path,
        cluster_data_dir: str | Path,
        regret_checkpoint_path: str | Path | None = None,
    ) -> None:
        self._header, _mapper, self._root = load_game_from_tree_header(tree_bin_path)
        self._node = self._root
        self._cluster_map = sp.CardsClusterMap(str(cluster_data_dir))
        self._factory = sp.ClusterCardsKeyFactory(self._cluster_map)
        self._cards = sp.RoundCards(self._header.n_players)
        self._regret: dict | None = None
        if regret_checkpoint_path is not None:
            self.load_regret_checkpoint(regret_checkpoint_path)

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

    def load_regret_checkpoint(self, path: str | Path) -> None:
        self._regret = load_regret_checkpoint(path)

    def reset_to_root(self) -> StrategyExplorer:
        self._node = self._root
        return self

    def collapse_chance(self) -> StrategyExplorer:
        self._node = collapse_chance_nodes(self._node)
        return self

    def apply_action(self, action_id: int) -> StrategyExplorer:
        self._node = self._node.apply_action_limit_chances(action_id)
        return self

    def apply_actions(self, action_ids: Iterator[int]) -> StrategyExplorer:
        for a in action_ids:
            self.apply_action(a)
        return self

    def build_infoset_key(self) -> sp.ClusterInfosetKey:
        """Build the key for the current **decision** node and current `round_cards`."""
        if self._node.get_type() != sp.GameNodeType.Decision:
            raise RuntimeError("build_infoset_key requires a decision node (call collapse_chance / apply betting actions)")
        info = self._node.get_current_player_infoset()
        action_key = sp.HashActionKey.from_round_actions(info.get_action_history())
        stage = self._node.get_current_stage()
        player = self._node.get_current_player()
        cards_key = self._factory.create_cards_key(self._cards, stage, player)
        return sp.ClusterInfosetKey(cards_key, action_key)

    def lookup_regret_data(self) -> sp.RegretData | None:
        if self._regret is None:
            return None
        key = self.build_infoset_key()
        return self._regret.get(key)

    def lookup_strategy(self) -> LabeledStrategy:
        """Regret-sum strategy aligned with `get_legal_actions()` indices."""
        if self._node.get_type() != sp.GameNodeType.Decision:
            raise RuntimeError("lookup_strategy requires a decision node")
        rd = self.lookup_regret_data()
        if rd is None:
            raise KeyError("No regret entry for current ClusterInfosetKey (check cards, clusters, rules, or path)")
        legal = list(self._node.get_legal_actions())
        probs = list(rd.get_regret_sum_strategy())
        if len(probs) != len(legal):
            raise RuntimeError(
                f"Regret vector length {len(probs)} != legal actions {len(legal)}"
            )
        return LabeledStrategy(legal_actions=legal, probabilities=probs)
