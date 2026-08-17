"""Compare two compatible machine-readable hollow MCCFR benchmark profiles."""

import argparse
import json
import sys
from dataclasses import dataclass
from pathlib import Path
from typing import Any, Sequence

import bench_report

@dataclass
class MetricComparison:
    """Median and range comparison for one benchmark metric."""

    metric: str
    baseline_median: int | float
    candidate_median: int | float
    absolute_delta: int | float
    percent_delta: float | None
    baseline_min: int | float
    baseline_max: int | float
    candidate_min: int | float
    candidate_max: int | float
    separated: bool

    def to_dict(self) -> dict[str, Any]:
        return {
            "metric": self.metric,
            "baseline_median": self.baseline_median,
            "candidate_median": self.candidate_median,
            "absolute_delta": self.absolute_delta,
            "percent_delta": self.percent_delta,
            "baseline_range": [self.baseline_min, self.baseline_max],
            "candidate_range": [self.candidate_min, self.candidate_max],
            "separated": self.separated,
        }


@dataclass
class BenchmarkComparison:
    """Complete comparison and non-fatal warnings."""

    baseline_dir: Path
    candidate_dir: Path
    metrics: list[MetricComparison]
    warnings: list[str]

    def to_dict(self) -> dict[str, Any]:
        return {
            "schema_version": 1,
            "baseline_dir": str(self.baseline_dir),
            "candidate_dir": str(self.candidate_dir),
            "warnings": self.warnings,
            "metrics": [metric.to_dict() for metric in self.metrics],
        }


def _game_config(game_info: dict[str, Any]) -> dict[str, Any]:
    board = game_info.get("board")
    if not isinstance(board, dict):
        board = {}
    return {
        "board.flop": board.get("flop"),
        "starting_stacks_chips": game_info.get("starting_stacks_chips"),
        "cluster_maps_path": game_info.get("cluster_maps_path"),
    }


def compare_profiles(
    baseline_dir: str | Path,
    candidate_dir: str | Path,
) -> BenchmarkComparison:
    """Validate compatibility and compare all aggregate metric series."""

    baseline = bench_report.build_report(Path(baseline_dir))
    candidate = bench_report.build_report(Path(candidate_dir))
    differences: list[str] = []

    run_config_fields = (
        "deals_requested",
        "seed",
        "equity_data_dir",
        "threads_actual",
        "samples_per_sync",
        "merge_groups",
        "ntiming",
    )
    game_config_fields = (
        "board.flop",
        "starting_stacks_chips",
        "cluster_maps_path",
    )

    for field in run_config_fields:
        baseline_value = baseline.config.get(field, "<missing>")
        candidate_value = candidate.config.get(field, "<missing>")
        if baseline_value != candidate_value:
            differences.append(
                f"config.{field}: baseline {baseline_value!r}, "
                f"candidate {candidate_value!r}"
            )
    baseline_game = _game_config(json.loads(Path(baseline.config["game_info"]).read_text()))
    candidate_game = _game_config(json.loads(Path(candidate.config["game_info"]).read_text()))
    for field in game_config_fields:
        baseline_value = baseline_game.get(field, "<missing>")
        candidate_value = candidate_game.get(field, "<missing>")
        if baseline_value != candidate_value:
            differences.append(
                f"game_info.{field}: baseline {baseline_value!r}, "
                f"candidate {candidate_value!r}"
            )
    if baseline.config.get("ndebug") is not True:
        differences.append(
            f"config.ndebug: baseline expected true, actual "
            f"{baseline.config.get('ndebug')!r}"
        )
    if candidate.config.get("ndebug") is not True:
        differences.append(
            f"config.ndebug: candidate expected true, actual "
            f"{candidate.config.get('ndebug')!r}"
        )
    if differences:
        raise ValueError("profiles are not comparable:\n" + "\n".join(differences))

    warnings: list[str] = []
    baseline_sha = baseline.metadata.get("executable_info", {}).get("binary_sha256")
    candidate_sha = candidate.metadata.get("executable_info", {}).get("binary_sha256")
    if baseline_sha == candidate_sha:
        warnings.append(
            f"executable_info.binary_sha256 is identical ({baseline_sha}); comparing a build to itself"
        )

    metrics: list[MetricComparison] = []
    for name, baseline_stats in baseline.series.items():
        if name not in candidate.series:
            raise ValueError(f"candidate report is missing metric series {name!r}")
        candidate_stats = candidate.series[name]
        baseline_median = baseline_stats["median"]
        candidate_median = candidate_stats["median"]
        delta = candidate_median - baseline_median
        percent_delta = (
            100.0 * delta / baseline_median if baseline_median != 0 else None
        )
        separated = (
            baseline_stats["max"] < candidate_stats["min"]
            or candidate_stats["max"] < baseline_stats["min"]
        )
        metrics.append(
            MetricComparison(
                metric=name,
                baseline_median=baseline_median,
                candidate_median=candidate_median,
                absolute_delta=delta,
                percent_delta=percent_delta,
                baseline_min=baseline_stats["min"],
                baseline_max=baseline_stats["max"],
                candidate_min=candidate_stats["min"],
                candidate_max=candidate_stats["max"],
                separated=separated,
            )
        )
    return BenchmarkComparison(
        baseline_dir=baseline.profile_dir,
        candidate_dir=candidate.profile_dir,
        metrics=metrics,
        warnings=warnings,
    )


def format_comparison(comparison: BenchmarkComparison) -> str:
    """Format a plain-text comparison table."""

    lines = [
        f"Baseline:  {comparison.baseline_dir}",
        f"Candidate: {comparison.candidate_dir}",
        (
            f"{'metric':32} {'baseline':>12} {'candidate':>12} {'delta':>12} "
            f"{'delta %':>10} {'baseline range':>21} {'candidate range':>21} result"
        ),
    ]
    for metric in comparison.metrics:
        percent = "n/a" if metric.percent_delta is None else f"{metric.percent_delta:.2f}%"
        result = "separated" if metric.separated else "NOT SEPARATED"
        lines.append(
            f"{metric.metric:32} {metric.baseline_median:>12g} "
            f"{metric.candidate_median:>12g} {metric.absolute_delta:>12g} "
            f"{percent:>10} "
            f"{f'[{metric.baseline_min:g}, {metric.baseline_max:g}]':>21} "
            f"{f'[{metric.candidate_min:g}, {metric.candidate_max:g}]':>21} {result}"
        )
    lines.extend(f"WARNING: {warning}" for warning in comparison.warnings)
    return "\n".join(lines)


def main(argv: Sequence[str] | None = None) -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("baseline_dir", type=Path)
    parser.add_argument("candidate_dir", type=Path)
    parser.add_argument("--json", action="store_true", dest="print_json")
    args = parser.parse_args(argv)

    try:
        comparison = compare_profiles(args.baseline_dir, args.candidate_dir)
    except ValueError as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1
    if args.print_json:
        print(json.dumps(comparison.to_dict(), indent=2))
    else:
        print(format_comparison(comparison))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
