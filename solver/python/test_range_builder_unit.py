"""Unit tests for range_builder (no solver_py required)."""

from __future__ import annotations

import sys
import unittest
from pathlib import Path

_REPO = Path(__file__).resolve().parents[2]
_SOLVER_PY = _REPO / "solver" / "python"
if str(_SOLVER_PY) not in sys.path:
    sys.path.insert(0, str(_SOLVER_PY))

import strategy_mix_grid as smg

import range_builder as rb


class TestGridCellToHandKey(unittest.TestCase):
    def test_aa_top_left(self) -> None:
        self.assertEqual(rb.grid_cell_to_hand_key(0, 0), "AA")

    def test_22_bottom_right(self) -> None:
        self.assertEqual(rb.grid_cell_to_hand_key(12, 12), "22")

    def test_matches_chart_cell_indices_pairs(self) -> None:
        for c1 in range(52):
            for c2 in range(c1 + 1, 52):
                i, j = smg.chart_cell_indices(c1, c2)
                if smg.card_rank(c1) == smg.card_rank(c2):
                    key = rb.grid_cell_to_hand_key(i, j)
                    r = smg.card_rank(c1)
                    rk = rb.RANK_LABELS[r]
                    self.assertEqual(key, rk + rk)

    def test_matches_chart_cell_indices_suited(self) -> None:
        as_ = 12 * 4 + 0
        ks = 11 * 4 + 0
        i, j = smg.chart_cell_indices(as_, ks)
        self.assertEqual(rb.grid_cell_to_hand_key(i, j), "AKs")

    def test_matches_chart_cell_indices_offsuit(self) -> None:
        as_ = 12 * 4 + 0
        kh = 11 * 4 + 1
        i, j = smg.chart_cell_indices(as_, kh)
        self.assertEqual(rb.grid_cell_to_hand_key(i, j), "AKo")

    def test_aqs_upper_triangle(self) -> None:
        # AQs: rh=12, rl=10 -> i=0, j=2
        self.assertEqual(rb.grid_cell_to_hand_key(0, 2), "AQs")


class TestIterAllHandKeys(unittest.TestCase):
    def test_count_and_unique(self) -> None:
        keys = list(rb.iter_all_hand_keys())
        self.assertEqual(len(keys), 169)
        self.assertEqual(len(set(keys)), 169)


class TestParseRangeValue(unittest.TestCase):
    def test_examples(self) -> None:
        self.assertIsNone(rb.parse_range_value(""))
        self.assertIsNone(rb.parse_range_value("  "))
        self.assertEqual(rb.parse_range_value("0.35"), 0.35)
        self.assertEqual(rb.parse_range_value("35"), 0.35)
        self.assertEqual(rb.parse_range_value("35%"), 0.35)
        self.assertEqual(rb.parse_range_value("100%"), 1.0)
        self.assertEqual(rb.parse_range_value("1"), 1.0)
        self.assertIsNone(rb.parse_range_value("101"))
        self.assertIsNone(rb.parse_range_value("foo"))


class TestFormatDataLines(unittest.TestCase):
    def test_nonzero_only_sorted(self) -> None:
        d = {"ZZ": 0.0, "AA": 1.0, "AKs": 0.5}
        s = rb.format_data_lines(d)
        self.assertIn('data["AA"] = 1', s)
        self.assertIn('data["AKs"] = 0.5', s)
        self.assertNotIn("ZZ", s)


if __name__ == "__main__":
    unittest.main()
