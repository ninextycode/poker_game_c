"""Fast unit tests for strategy_mix_grid (no StrategyExplorer — no cluster / regret load)."""

from __future__ import annotations

import sys
import unittest
from pathlib import Path

# solver_py from CMake build (same as regret_checkpoints.ipynb).
_REPO = Path(__file__).resolve().parents[2]
_PYTHON_LIB = _REPO / "build" / "python_lib"
_SOLVER_PY = _REPO / "solver" / "python"
if str(_PYTHON_LIB) not in sys.path:
    sys.path.insert(0, str(_PYTHON_LIB))
if str(_SOLVER_PY) not in sys.path:
    sys.path.insert(0, str(_SOLVER_PY))

import numpy as np

import strategy_mix_grid as smg


class TestUnorderedPairIndexing(unittest.TestCase):
    def test_enumeration_matches_index(self) -> None:
        for idx, (c1, c2) in enumerate(smg.iter_unordered_pairs()):
            self.assertEqual(smg.unordered_pair_index(c1, c2), idx)
            self.assertEqual(smg.index_to_unordered_pair(idx), (c1, c2))

    def test_unordered_pair_index_symmetric(self) -> None:
        self.assertEqual(smg.unordered_pair_index(5, 12), smg.unordered_pair_index(12, 5))


class TestWeightedMixIdentity(unittest.TestCase):
    def test_uniform_weights_match_unweighted_mean(self) -> None:
        """When all w_h are equal in a cell, weighted mix equals unweighted mean of σ."""
        p1 = np.array([0.7, 0.3])
        p2 = np.array([0.5, 0.5])
        w1, w2 = 1.0, 1.0
        mix_w = (w1 * p1 + w2 * p2) / (w1 + w2)
        mix_u = (p1 + p2) / 2.0
        np.testing.assert_allclose(mix_w, mix_u)


class TestChartCellIndices(unittest.TestCase):
    def test_aa_top_left(self) -> None:
        # Two aces: rank 12, any suits
        i, j = smg.chart_cell_indices(48, 49)
        self.assertEqual((i, j), (0, 0))

    def test_22_bottom_right(self) -> None:
        i, j = smg.chart_cell_indices(0, 1)
        self.assertEqual((i, j), (12, 12))

    def test_aks_suited_upper_triangle(self) -> None:
        # As Ks: same suit, ranks 12 and 11
        as_ = 12 * 4 + 0
        ks = 11 * 4 + 0
        i, j = smg.chart_cell_indices(as_, ks)
        self.assertLess(i, j)

    def test_ako_offsuit_lower_triangle(self) -> None:
        as_ = 12 * 4 + 0
        kh = 11 * 4 + 1
        i, j = smg.chart_cell_indices(as_, kh)
        self.assertGreater(i, j)


class TestCardLabelRoundtrip(unittest.TestCase):
    def test_as_ks_roundtrip(self) -> None:
        for label in ("As", "Kh", "7d", "2c", "Ts"):
            idx = smg.card_index_from_short(label)
            self.assertEqual(smg.format_card_short(idx), label[0].upper() + label[1].lower())


class TestSortActions(unittest.TestCase):
    def test_order(self) -> None:
        self.assertEqual(
            smg.sort_actions_cold_to_hot([2000, -1, 0, 500]),
            [-1, 0, 500, 2000],
        )


class TestDiscreteActionColors(unittest.TestCase):
    def test_fold_check_fixed(self) -> None:
        c = smg.discrete_action_colors([-1, 0, 500, 2000])
        self.assertEqual(c[-1][:3], (0.55, 0.78, 0.95))
        self.assertEqual(c[0][:3], (0.28, 0.62, 0.28))
        self.assertIn(500, c)
        self.assertIn(2000, c)


if __name__ == "__main__":
    unittest.main()
