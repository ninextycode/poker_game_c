"""Validate and aggregate machine-readable hollow MCCFR benchmark run info."""

import argparse
import json
import math
import statistics
import sys
from dataclasses import dataclass
from pathlib import Path
from typing import Any, NamedTuple, Sequence


class RunInfo(NamedTuple):
    path: Path
    run: dict[str, Any]
    counts: dict[str, Any]
    threads: dict[str, Any]
    build: dict[str, Any]
    config: dict[str, Any]
    record_pool: dict[str, Any]
    game_info_link: str


@dataclass
class BenchmarkAggregate:
    profile_dir: Path
    metadata: dict[str, Any]
    config: dict[str, Any]
    series: dict[str, dict[str, int | float]]
    derived: dict[str, float | None]

    def to_dict(self) -> dict[str, Any]:
        return {
            "schema_version": 1,
            "profile_dir": str(self.profile_dir),
            "config": self.config,
            "series": self.series,
            "derived": self.derived,
        }

    def __str__(self) -> str:    
        """Format a compact human-readable benchmark summary."""
        lines = [f"Benchmark report: {self.profile_dir}"]
        lines += [
            f"  {name}: median={stats['median']} min={stats['min']} max={stats['max']} n={stats['n']}"
            for name, stats in self.series.items()
        ]
        lines += [
            f"  {name}: {'n/a' if value is None else f'{value:.6f}'}"
            for name, value in self.derived.items()
        ]
        if self.config.get("ndebug") is not True:
            lines.append("  WARNING: NDEBUG is false; this is not a production benchmark build")
        return "\n".join(lines)


def _is_number(v):
    return type(v) in (int, float) and math.isfinite(v)


def _raise_on_invalid_runinfo(runinfo: RunInfo) -> None:
    for name in ("run", "counts", "threads", "build", "config"):
        value = getattr(runinfo, name)
        if not isinstance(value, dict):
            raise ValueError(f"{runinfo.path}: {name}: expected object, actual {value}")

    run_count_fields = {
        "run": ("run_wall_time_s", "traversal_phase_wall_time_s", "reduction_wall_time_s", "traversal_busy_time_s"),
        "counts": ("deals_requested", "deals_executed", "target_traversals_executed", "records_accumulated", "cycles"),
    }

    for name, fields in run_count_fields.items():
        section = getattr(runinfo, name)
        for field in fields:
            if not _is_number(section.get(field)):
                raise ValueError(
                    f"{runinfo.path}: {name}.{field}: expected numeric value, "
                    f"actual {repr(section.get(field))}"
                )

    if not isinstance(runinfo.record_pool, dict):
        raise ValueError(f"{runinfo.path}: record_pool: expected object, actual {runinfo.record_pool!r}")
    for field in ("peak_record_capacity", "growth_events"):
        if not _is_number(runinfo.record_pool.get(field)):
            raise ValueError(
                f"{runinfo.path}: record_pool.{field}: expected numeric value, "
                f"actual {repr(runinfo.record_pool.get(field))}"
            )

    if not isinstance(runinfo.game_info_link, str):
        raise ValueError(f"{runinfo.path}: game_info: expected string link, actual {runinfo.game_info_link!r}")

    game_info_path = (runinfo.path.parent / runinfo.game_info_link).resolve()
    if not game_info_path.is_file():
        raise ValueError(
            f"{runinfo.path}: game_info: expected existing file, actual missing {game_info_path}"
        )


def _load_run(path: Path) -> RunInfo:
    raw = json.loads(path.read_text())

    info_data = RunInfo(
        path=path,
        run=raw.get("run"),
        counts=raw.get("counts"),
        threads=raw.get("threads"),
        build=raw.get("build"),
        config=raw.get("config"),
        record_pool=raw.get("record_pool"),
        game_info_link=raw.get("game_info"),
    )

    _raise_on_invalid_runinfo(info_data)

    return info_data


def _validate_run(run: RunInfo) -> None:
    if run.counts["deals_executed"] != run.counts["deals_requested"]:
        raise ValueError(
            f"{run.path}: counts.deals_executed: "
            f"expected {run.counts['deals_requested']}, "
            f"actual {run.counts['deals_executed']}"
        )

    actual = run.threads.get("n_run_threads")
    samples = run.threads.get("samples_per_sync")
    theoretic_cycles = math.ceil(run.counts["deals_requested"] / (samples * actual))
    if run.counts["cycles"] != theoretic_cycles:
        raise ValueError(
            f"{run.path}: counts.cycles: "
            f"expected {theoretic_cycles}, "
            f"actual {run.counts['cycles']}"
        )


def _find_run_info_paths(profile: Path) -> list[Path]:
    paths: list[Path] = []
    for run_dir in sorted(profile.glob("clean-run-*-output")):
        info_dir = run_dir / "run_info"
        run_info_files = list(info_dir.glob("run_info_*.json"))
        if len(run_info_files) != 1:
            raise ValueError(
                f"{info_dir}: run_info: expected exactly one file, actual {len(run_info_files)}"
            )
        paths.append(run_info_files[0])
    return paths


def _build_config(run: RunInfo) -> dict[str, Any]:
    return {
        "deals_requested": run.counts["deals_requested"],
        "seed": run.config.get("seed"),
        "equity_data_dir": run.config.get("equity_data_dir"),
        "threads_requested": run.threads.get("requested"),
        "threads_actual": run.threads.get("n_run_threads"),
        "mp": run.threads.get("mp"),
        "samples_per_sync": run.threads.get("samples_per_sync"),
        "merge_groups": run.threads.get("merge_groups"),
        "ndebug": run.build.get("ndebug"),
        "ntiming": run.build.get("ntiming"),
        "game_info": str((run.path.parent / run.game_info_link).resolve()),
    }


def build_report(profile_dir: str | Path) -> BenchmarkAggregate:
    """Load, validate, and aggregate a benchmark profile directory."""

    profile = Path(profile_dir)
    metadata = json.loads((profile / "metadata.json").read_text())
    paths = _find_run_info_paths(profile)
    expected_runs = metadata.get("clean_runs")
    if expected_runs is not None and expected_runs != len(paths):
        raise ValueError(
            f"{profile}: clean_runs: expected {expected_runs} run-info paths, "
            f"actual {len(paths)}"
        )
    runs = [_load_run(path) for path in paths]

    if len(runs) == 0:
        raise ValueError(f"{profile}: no run-info paths found")

    for run in runs:
        _validate_run(run)
    
    
    n_run_threads = runs[0].threads.get("n_run_threads")
    for run in runs:
        this_n_run_threads = run.threads.get("n_run_threads")
        if this_n_run_threads != n_run_threads:
            raise ValueError(
                f"{profile}: threads.n_run_threads: different n_run_threads values {n_run_threads}, {this_n_run_threads} "
                f"in {runs[0].path} and {run.path}"
            )

    ntiming_set = runs[0].build.get("ntiming") is True
    values = {
        "run_wall_time_s": [run.run["run_wall_time_s"] for run in runs],
        "cycles": [run.counts["cycles"] for run in runs],
        "peak_record_capacity": [run.record_pool["peak_record_capacity"] for run in runs],
        "growth_events": [run.record_pool["growth_events"] for run in runs],
    }
    if not ntiming_set:
        for name in ("traversal_phase_wall_time_s", "reduction_wall_time_s"):
            values[name] = [run.run[name] for run in runs]

    series = {
        name: {
            "median": statistics.median(items),
            "min": min(items),
            "max": max(items),
            "n": len(items),
        }
        for name, items in values.items()
        if len(items) > 0
    }

    run_wall = series["run_wall_time_s"]["median"]
    target_traversals = statistics.median(
        run.counts["target_traversals_executed"] for run in runs
    )

    derived: dict[str, float | None] = {
        "target_traversals_per_second": None,
        "reduction_share_pct": None,
        "parallel_efficiency_pct": None,
    }

    derived["target_traversals_per_second"] = (
        target_traversals / run_wall if run_wall > 0 else None
    )
    if not ntiming_set:
        traversal = series["traversal_phase_wall_time_s"]["median"]
        reduction = series["reduction_wall_time_s"]["median"]
        busy = statistics.median(run.run["traversal_busy_time_s"] for run in runs)
        threads = runs[0].threads.get("n_run_threads")
        total = traversal + reduction
        derived["reduction_share_pct"] = 100 * reduction / total if total > 0 else None
        if traversal > 0 and _is_number(threads) and threads > 0:
            derived["parallel_efficiency_pct"] = 100 * busy / (traversal * threads)

    config = _build_config(runs[0])

    return BenchmarkAggregate(profile, metadata, config, series, derived)


def main(argv: Sequence[str] | None = None) -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("profile_dir", type=Path)
    parser.add_argument("--json", action="store_true", dest="print_json")
    args = parser.parse_args(argv)

    try:
        report = build_report(args.profile_dir)
    except ValueError as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1
    output = report.to_dict()
    (args.profile_dir / "report.json").write_text(
        json.dumps(output, indent=2) + "\n", encoding="utf-8"
    )
    if args.print_json:
        print(json.dumps(output, indent=2))
    else:
        print(str(report))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
