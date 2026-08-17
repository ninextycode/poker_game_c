"""Unit tests for machine-readable benchmark reporting."""

import copy
import json
import shutil
import sys
import tempfile
import unittest
from pathlib import Path
from typing import Any, Sequence

_SOLVER_PY = Path(__file__).resolve().parent
if str(_SOLVER_PY) not in sys.path:
    sys.path.insert(0, str(_SOLVER_PY))

import bench_report

_RUN_INFO_TS = "20260806_120000"

_RUN_INFO: dict[str, Any] = {
    "schema_version": 1,
    "run": {
        "run_wall_time_s": 10.0,
        "traversal_phase_wall_time_s": 8.0,
        "reduction_wall_time_s": 2.0,
        "traversal_busy_time_s": 24.0,
        "main_loop_s": 11.0,
        "training_run_only_s": 10.5,
    },
    "counts": {
        "deals_requested": 25,
        "deals_executed": 25,
        "target_traversals_executed": 75,
        "records_accumulated": 1000,
        "cycles": 3,
    },
    "threads": {
        "requested": 4,
        "n_run_threads": 4,
        "mp": True,
        "samples_per_sync": 3,
        "merge_groups": 2,
    },
    "build": {
        "ndebug": True,
        "ntiming": False,
    },
    "config": {
        "seed": 1,
        "equity_data_dir": "data/final_mph",
    },
    "record_pool": {
        "peak_record_count": 90,
        "peak_record_capacity": 100,
        "growth_events": 1,
        "per_worker": [],
    },
    "game_info": "../game_information/game_info.json",
}

_METADATA: dict[str, Any] = {
    "captured_at": "2026-08-06T00:00:00+00:00",
    "mode": "clean-only",
    "executable_info": {
        "path": "build/bin/hollow_mccfr_track_postflop_solver_exec",
        "binary_sha256": "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",
    },
}

_GAME_INFO: dict[str, Any] = {
    "schema_version": 6,
    "num_players": 6,
    "small_blind_chips": 50,
    "big_blind_chips": 100,
    "starting_stacks_chips": [2000, 2000, 2000, 2000, 2000, 2000],
    "cluster_maps_path": "data/clusters",
    "board": {
        "flop": [0, 1, 2],
        "turn": None,
        "river": None,
    },
    "voluntary_action_history": [[], [], [], []],
    "hand_data": [
        {"player_index": 0, "kind": "range", "range_file": "player_0_range.bin"},
        {"player_index": 1, "kind": "range", "range_file": "player_1_range.bin"},
        {"player_index": 2, "kind": "range", "range_file": "player_2_range.bin"},
    ],
}


def write_profile(
    root: Path,
    runs: Sequence[dict[str, Any]],
    *,
    metadata: dict[str, Any] | None = None,
    game_info: dict[str, Any] | None = None,
) -> Path:
    """Write a profile directory; returns its path."""

    root.mkdir(parents=True, exist_ok=True)
    game = copy.deepcopy(_GAME_INFO if game_info is None else game_info)
    meta = copy.deepcopy(_METADATA if metadata is None else metadata)
    meta.setdefault("clean_runs", len(runs))
    for index, run_data in enumerate(runs, start=1):
        run_dir = root / f"clean-run-{index}-output"
        info_dir = run_dir / "run_info"
        game_dir = run_dir / "game_information"
        info_dir.mkdir(parents=True, exist_ok=True)
        game_dir.mkdir(parents=True, exist_ok=True)
        (info_dir / f"run_info_{_RUN_INFO_TS}.json").write_text(
            json.dumps(run_data, indent=2) + "\n"
        )
        (game_dir / "game_info.json").write_text(json.dumps(game, indent=2) + "\n")
    (root / "metadata.json").write_text(json.dumps(meta, indent=2) + "\n")
    return root


def _three_run_profile(path: Path) -> Path:
    specs = [
        (10.0, 8.0, 2.0, 24.0, 100),
        (12.0, 9.0, 3.0, 27.0, 120),
        (14.0, 10.0, 4.0, 30.0, 110),
    ]
    runs: list[dict[str, Any]] = []
    for wall, traversal, reduction, busy, peak in specs:
        run = copy.deepcopy(_RUN_INFO)
        run["run"]["run_wall_time_s"] = wall
        run["run"]["traversal_phase_wall_time_s"] = traversal
        run["run"]["reduction_wall_time_s"] = reduction
        run["run"]["traversal_busy_time_s"] = busy
        run["record_pool"]["peak_record_capacity"] = peak
        runs.append(run)
    return write_profile(path, runs)


class BenchReportTest(unittest.TestCase):
    def setUp(self) -> None:
        self._temp = tempfile.TemporaryDirectory()
        self.profile = _three_run_profile(Path(self._temp.name) / "profile")

    def tearDown(self) -> None:
        self._temp.cleanup()

    def _write_run(self, name: str, run: dict[str, Any]) -> Path:
        return write_profile(Path(self._temp.name) / name, [run])

    def test_aggregates_medians_ranges_and_derived_ratios(self) -> None:
        report = bench_report.build_report(self.profile)

        self.assertEqual(
            report.series["run_wall_time_s"],
            {"median": 12.0, "min": 10.0, "max": 14.0, "n": 3},
        )
        self.assertEqual(
            report.series["peak_record_capacity"],
            {"median": 110, "min": 100, "max": 120, "n": 3},
        )
        self.assertAlmostEqual(report.derived["target_traversals_per_second"], 6.25)
        self.assertAlmostEqual(report.derived["reduction_share_pct"], 25.0)
        self.assertAlmostEqual(report.derived["parallel_efficiency_pct"], 75.0)
        self.assertEqual(report.config["deals_requested"], 25)
        self.assertEqual(report.series["cycles"]["median"], 3)

    def test_deals_executed_mismatch_raises_naming_field(self) -> None:
        run = copy.deepcopy(_RUN_INFO)
        run["counts"]["deals_executed"] = 24
        profile = self._write_run("bad-deals", run)

        with self.assertRaisesRegex(ValueError, r"counts\.deals_executed"):
            bench_report.build_report(profile)

    def test_cycle_mismatch_raises_naming_field(self) -> None:
        run = copy.deepcopy(_RUN_INFO)
        run["counts"]["cycles"] = 2
        profile = self._write_run("bad-cycles", run)

        with self.assertRaisesRegex(ValueError, r"counts\.cycles"):
            bench_report.build_report(profile)

    def test_requested_and_actual_threads_are_both_reported(self) -> None:
        run = copy.deepcopy(_RUN_INFO)
        run["threads"]["n_run_threads"] = 8
        run["counts"]["cycles"] = 2
        profile = self._write_run("thread-mismatch", run)

        config = bench_report.build_report(profile).config
        self.assertEqual(config["threads_requested"], 4)
        self.assertEqual(config["threads_actual"], 8)

    def test_differing_actual_threads_across_runs_raises(self) -> None:
        first = copy.deepcopy(_RUN_INFO)
        second = copy.deepcopy(_RUN_INFO)
        second["threads"]["n_run_threads"] = 8
        second["counts"]["cycles"] = 2
        profile = write_profile(Path(self._temp.name) / "thread-drift", [first, second])

        with self.assertRaisesRegex(ValueError, r"threads\.n_run_threads"):
            bench_report.build_report(profile)

    def test_multiple_run_info_files_raises(self) -> None:
        run_info_dir = self.profile / "clean-run-1-output/run_info"
        (run_info_dir / "run_info_20260806_120001.json").write_text(
            (run_info_dir / f"run_info_{_RUN_INFO_TS}.json").read_text()
        )

        with self.assertRaisesRegex(
            ValueError, r"clean-run-1-output/run_info.*expected exactly one"
        ):
            bench_report.build_report(self.profile)

    def test_missing_run_info_directory_raises_naming_the_run(self) -> None:
        shutil.rmtree(self.profile / "clean-run-2-output/run_info")

        with self.assertRaisesRegex(ValueError, r"clean-run-2-output/run_info"):
            bench_report.build_report(self.profile)

    def test_fewer_runs_than_clean_runs_raises(self) -> None:
        profile = write_profile(
            Path(self._temp.name) / "missing-run",
            [copy.deepcopy(_RUN_INFO), copy.deepcopy(_RUN_INFO)],
            metadata={**copy.deepcopy(_METADATA), "clean_runs": 3},
        )

        with self.assertRaisesRegex(ValueError, r"clean_runs"):
            bench_report.build_report(profile)

    def test_null_record_pool_raises(self) -> None:
        run = copy.deepcopy(_RUN_INFO)
        run["record_pool"] = None
        profile = self._write_run("null-pool", run)

        with self.assertRaisesRegex(ValueError, r"record_pool"):
            bench_report.build_report(profile)

    def test_ntiming_omits_phase_series_and_nulls_derived_percentages(self) -> None:
        run = copy.deepcopy(_RUN_INFO)
        run["build"]["ntiming"] = True
        run["run"]["traversal_phase_wall_time_s"] = 0.0
        run["run"]["reduction_wall_time_s"] = 0.0
        profile = self._write_run("ntiming", run)

        report = bench_report.build_report(profile)
        self.assertNotIn("traversal_phase_wall_time_s", report.series)
        self.assertNotIn("reduction_wall_time_s", report.series)
        self.assertIsNone(report.derived["reduction_share_pct"])
        self.assertIsNone(report.derived["parallel_efficiency_pct"])
        self.assertIsNotNone(report.derived["target_traversals_per_second"])


if __name__ == "__main__":
    unittest.main()
