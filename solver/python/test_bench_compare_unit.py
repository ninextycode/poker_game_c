"""Unit tests for benchmark profile comparison."""

import copy
import sys
import tempfile
import unittest
from pathlib import Path
from typing import Any, Sequence

_SOLVER_PY = Path(__file__).resolve().parent
if str(_SOLVER_PY) not in sys.path:
    sys.path.insert(0, str(_SOLVER_PY))

import bench_compare
from test_bench_report_unit import _GAME_INFO, _METADATA, _RUN_INFO, write_profile

_BASELINE_SHA = "b" * 64
_CANDIDATE_SHA = "c" * 64


def _runs(*walls: float) -> list[dict[str, Any]]:
    runs: list[dict[str, Any]] = []
    for wall in walls:
        run = copy.deepcopy(_RUN_INFO)
        run["run"]["run_wall_time_s"] = wall
        runs.append(run)
    return runs


class BenchCompareTest(unittest.TestCase):
    def setUp(self) -> None:
        self._temp = tempfile.TemporaryDirectory()
        self.baseline = self._profile("baseline", _runs(10.0, 10.5), _BASELINE_SHA)
        self.candidate = self._profile("candidate", _runs(9.8, 10.2), _CANDIDATE_SHA)

    def tearDown(self) -> None:
        self._temp.cleanup()

    def _profile(
        self,
        name: str,
        runs: Sequence[dict[str, Any]],
        sha: str,
        *,
        game_info: dict[str, Any] | None = None,
    ) -> Path:
        metadata = copy.deepcopy(_METADATA)
        metadata["executable_info"]["binary_sha256"] = sha
        return write_profile(
            Path(self._temp.name) / name, runs, metadata=metadata, game_info=game_info
        )

    def _run_wall(self, comparison: bench_compare.BenchmarkComparison):
        return next(
            metric for metric in comparison.metrics if metric.metric == "run_wall_time_s"
        )

    def test_refuses_mismatched_run_config_and_names_field(self) -> None:
        runs = _runs(9.8, 10.2)
        for run in runs:
            run["config"]["equity_data_dir"] = "data/other_mph"
        candidate = self._profile("other-equity", runs, _CANDIDATE_SHA)

        with self.assertRaisesRegex(ValueError, r"config\.equity_data_dir"):
            bench_compare.compare_profiles(self.baseline, candidate)

    def test_refuses_differing_board_flop_and_names_field(self) -> None:
        game_info = copy.deepcopy(_GAME_INFO)
        game_info["board"]["flop"] = [3, 4, 5]
        candidate = self._profile(
            "flop-diff", _runs(9.8, 10.2), _CANDIDATE_SHA, game_info=game_info
        )

        with self.assertRaisesRegex(ValueError, r"game_info\.board\.flop"):
            bench_compare.compare_profiles(self.baseline, candidate)

    def test_refuses_differing_ntiming_builds(self) -> None:
        runs = _runs(9.8, 10.2)
        for run in runs:
            run["build"]["ntiming"] = True
            run["run"]["traversal_phase_wall_time_s"] = 0.0
            run["run"]["reduction_wall_time_s"] = 0.0
        ntiming = self._profile("ntiming", runs, _CANDIDATE_SHA)

        with self.assertRaisesRegex(ValueError, r"config\.ntiming"):
            bench_compare.compare_profiles(ntiming, self.candidate)

    def test_refuses_non_ndebug_build_on_either_side(self) -> None:
        for side in ("baseline", "candidate"):
            with self.subTest(side=side):
                runs = _runs(9.8, 10.2)
                for run in runs:
                    run["build"]["ndebug"] = False
                bad = self._profile(f"debug-{side}", runs, _CANDIDATE_SHA)
                pair = (bad, self.candidate) if side == "baseline" else (self.baseline, bad)

                with self.assertRaisesRegex(ValueError, rf"config\.ndebug: {side}"):
                    bench_compare.compare_profiles(*pair)

    def test_marks_overlapping_ranges_not_separated(self) -> None:
        comparison = bench_compare.compare_profiles(self.baseline, self.candidate)

        self.assertFalse(self._run_wall(comparison).separated)
        self.assertIn("NOT SEPARATED", bench_compare.format_comparison(comparison))

    def test_marks_disjoint_ranges_separated(self) -> None:
        candidate = self._profile("faster", _runs(9.6, 9.8), _CANDIDATE_SHA)
        comparison = bench_compare.compare_profiles(self.baseline, candidate)

        self.assertTrue(self._run_wall(comparison).separated)
        run_wall_line = next(
            line
            for line in bench_compare.format_comparison(comparison).splitlines()
            if line.startswith("run_wall_time_s")
        )
        self.assertNotIn("NOT SEPARATED", run_wall_line)

    def test_warns_only_when_comparing_a_build_to_itself(self) -> None:
        same = self._profile("same-build", _runs(9.8, 10.2), _BASELINE_SHA)
        same_build = bench_compare.compare_profiles(self.baseline, same)
        self.assertTrue(
            any("binary_sha256" in warning for warning in same_build.warnings)
        )

        different_build = bench_compare.compare_profiles(self.baseline, self.candidate)
        self.assertEqual(different_build.warnings, [])


if __name__ == "__main__":
    unittest.main()
