#!/usr/bin/env bash
set -euo pipefail
ROOT_DIR=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
cd "$ROOT_DIR"

# default values
MODE=all
DO_BUILD=true
DO_WARMUP=true
ENABLE_TIMING=OFF
DEAL_SAMPLES=2500000
SAMPLES_PER_SYNC=32
MERGE_GROUPS=12
THREADS=8  # 8 is the hardware cpu cores number, 16 cores are virtual
CLEAN_RUNS=5
SEED=1
STACK=20
FLOP=As6h7c
CLUSTERS=data/clusters
EQUITY_DATA=data/final_mph
PROFILE_ROOT=profiles
# defaults, override from the environment: OMP_WAIT_POLICY=ACTIVE ./benchmark_training.sh ...
# other OpenMP variables (e.g. GOMP_SPINCOUNT) pass through untouched
#
# OMP_WAIT_POLICY=ACTIVE spins at the two barriers per cycle instead of sleeping.
# parallel efficiency 98.7% -> 99.4%, test run() median 1.452 s -> 1.431 s, 
# Downsides: every core sits at 100% while waiting, which raises heat and lowers
# sustained clocks on long runs, and the spin time hides waits in profiles.
# PASSIVE stays the default.
OMP_WAIT_POLICY=${OMP_WAIT_POLICY:-PASSIVE}
OMP_DYNAMIC=${OMP_DYNAMIC:-FALSE}
OMP_PLACES=${OMP_PLACES:-cores}
OMP_PROC_BIND=${OMP_PROC_BIND:-close}

usage() {
    cat <<'EOF'
Usage: ./benchmark_training.sh [MODE] [OPTIONS]

Modes (exactly one; default: --all):
  --all            Build once, then warm-up, clean timings, perf stat, perf record.
  --clean-only     Warm-up plus repeated clean run() timings only.
  --profile-only   perf record only (no clean timing repetitions).
  --stat-only      perf stat only (no clean timing repetitions).

Options:
  --deal-samples N       Number of complete deals (default: 2500000).
  --iterations N         Alias for --deal-samples.
  --samples-per-sync N   Deals per worker per sync (default: 32).
  --merge-groups N       Parallel merge groups; 0 is serial (default: 12).
  --threads N            OpenMP threads (default: 16).
  --clean-runs N         Measured repetitions (default: 5).
  --timing               Build with per-cycle phase timers (default: off).
  --no-build             Skip cmake configure/build (reuse existing binary).
  --no-warmup            Skip the unmeasured warm-up run.
  -h, --help             Show this help.

Throughput screening runs the NTIMING build (build/). Pass --timing only when
you need the traversal/reduction split or parallel efficiency; those fields are
zero otherwise, it builds into build-timing/, and bench_compare.py refuses to
compare across the two builds.

--all and --clean-only validate the profile and print a summary when finished
(solver/python/bench_report.py; also writes report.json into the profile).
Re-run it on any profile with:
  python3 solver/python/bench_report.py PROFILE_DIR

Compare compatible profiles with:
  python3 solver/python/bench_compare.py BASELINE_DIR CANDIDATE_DIR
EOF
}
while (( $# > 0 )); do
    case "$1" in
        --all|--clean-only|--profile-only|--stat-only) MODE=${1#--}; shift ;;
        --deal-samples|--iterations)
            (( $# >= 2 )) || { echo "error: $1 requires a value" >&2; usage >&2; exit 2; }
            DEAL_SAMPLES=$2; shift 2 ;;
        --deal-samples=*|--iterations=*)
            DEAL_SAMPLES=${1#*=}; shift ;;
        --samples-per-sync)
            (( $# >= 2 )) || { echo "error: $1 requires a value" >&2; exit 2; }
            SAMPLES_PER_SYNC=$2; shift 2 ;;
        --samples-per-sync=*) SAMPLES_PER_SYNC=${1#*=}; shift ;;
        --merge-groups)
            (( $# >= 2 )) || { echo "error: $1 requires a value" >&2; exit 2; }
            MERGE_GROUPS=$2; shift 2 ;;
        --merge-groups=*) MERGE_GROUPS=${1#*=}; shift ;;
        --threads)
            (( $# >= 2 )) || { echo "error: $1 requires a value" >&2; exit 2; }
            THREADS=$2; shift 2 ;;
        --threads=*) THREADS=${1#*=}; shift ;;
        --clean-runs)
            (( $# >= 2 )) || { echo "error: $1 requires a value" >&2; exit 2; }
            CLEAN_RUNS=$2; shift 2 ;;
        --clean-runs=*) CLEAN_RUNS=${1#*=}; shift ;;
        --timing) ENABLE_TIMING=ON; shift ;;
        --no-build) DO_BUILD=false; shift ;;
        --no-warmup) DO_WARMUP=false; shift ;;
        -h|--help) usage; exit 0 ;;
        *) echo "error: unknown argument: $1" >&2; usage >&2; exit 2 ;;
    esac
done
# flipping ENABLE_TIMING rebuilds everything, so each build gets its own directory
if [[ "$ENABLE_TIMING" == ON ]]; then
    BUILD_DIR=build-timing
else
    BUILD_DIR=build
fi
BIN="$BUILD_DIR/bin/hollow_mccfr_track_postflop_solver_exec"
for var in DEAL_SAMPLES SAMPLES_PER_SYNC THREADS CLEAN_RUNS; do
    [[ "${!var}" =~ ^[1-9][0-9]*$ ]] || {
        echo "error: $var must be a positive integer: ${!var}" >&2; exit 2
    }
done
[[ "$MERGE_GROUPS" =~ ^[0-9]+$ ]] || {
    echo "error: MERGE_GROUPS must be a non-negative integer: $MERGE_GROUPS" >&2
    exit 2
}
if [[ "$MODE" != clean-only ]] && ! command -v perf >/dev/null 2>&1; then
    echo "error: perf is not installed or is not on PATH" >&2
    exit 1
fi
if [[ "$DO_BUILD" == true ]]; then
    cmake -S . -B "$BUILD_DIR" \
        -DCMAKE_BUILD_TYPE:STRING=Release \
        -DENABLE_DEBUG=OFF \
        -DENABLE_TIMING="$ENABLE_TIMING"
    cmake --build "$BUILD_DIR" --target hollow_mccfr_track_postflop_solver_exec \
        --config Release -j16
fi
[[ -x "$BIN" ]] || { echo "error: benchmark binary is missing or not executable: $BIN" >&2; exit 1; }
[[ -d "$CLUSTERS" ]] || { echo "error: clusters directory does not exist: $CLUSTERS" >&2; exit 1; }
[[ -d "$EQUITY_DATA" ]] || { echo "error: equity-data directory does not exist: $EQUITY_DATA" >&2; exit 1; }
STAMP=$(date +%Y%m%d-%H%M%S)
PROFILE_DIR="$PROFILE_ROOT/hollow-postflop-$STAMP"
mkdir "$PROFILE_DIR"
COMMON_ARGS=(
    --iterations "$DEAL_SAMPLES" --flop "$FLOP" --stack "$STACK"
    --clusters "$CLUSTERS" --mp --equity-data "$EQUITY_DATA" --seed "$SEED"
    --samples-per-sync "$SAMPLES_PER_SYNC" --merge-groups "$MERGE_GROUPS"
)
run_with_omp() {
    OMP_WAIT_POLICY="$OMP_WAIT_POLICY" \
    OMP_DYNAMIC="$OMP_DYNAMIC" \
    OMP_NUM_THREADS="$THREADS" \
    OMP_PLACES="$OMP_PLACES" \
    OMP_PROC_BIND="$OMP_PROC_BIND" \
    "$@"
}

write_metadata() {
    python3 - "$PROFILE_DIR/metadata.json" \
        "$(date --iso-8601=seconds)" "$MODE" "$BIN" "$(sha256sum "$BIN" | awk '{print $1}')" \
        "$CLEAN_RUNS" <<'PY'
import json, sys
p, captured, mode, binary, binary_sha256, runs = sys.argv[1:]
data = {
    "captured_at": captured,
    "mode": mode,
    "clean_runs": int(runs),
    "executable_info": {
        "path": binary,
        "binary_sha256": binary_sha256,
    },
}
with open(p, "w", encoding="utf-8") as out:
    json.dump(data, out, indent=2)
    out.write("\n")
PY
}

write_metadata


run_warmup() {
    [[ "$DO_WARMUP" == true ]] || return 0
    echo "Starting unmeasured warm-up run (log: $PROFILE_DIR/warmup.log)"
    run_with_omp "$BIN" "${COMMON_ARGS[@]}" --output-dir "$PROFILE_DIR/warmup-output" \
        > "$PROFILE_DIR/warmup.log" 2>&1
}

run_clean_repetitions() {
    for ((run = 1; run <= CLEAN_RUNS; ++run)); do
        echo "Starting clean run $run of $CLEAN_RUNS (log: $PROFILE_DIR/clean-run-$run.log)"
        run_with_omp "$BIN" "${COMMON_ARGS[@]}" \
            --metrics-json \
            --output-dir "$PROFILE_DIR/clean-run-$run-output" \
            > "$PROFILE_DIR/clean-run-$run.log" 2>&1
    done
}

# perf record (profile) periodically samples the call stack 
# it tells where the cycles are spent, symbol by symbol,
# at the cost of a large perf.data and signifcant overhead 
run_profile_only() {
    run_with_omp perf record -F 499 -e cycles:u --call-graph dwarf,8192 \
        -o "$PROFILE_DIR/perf.data" -- "$BIN" "${COMMON_ARGS[@]}" \
        --output-dir "$PROFILE_DIR/solver-output" 2>&1 | tee "$PROFILE_DIR/run.log"
    perf report -i "$PROFILE_DIR/perf.data" --stdio > "$PROFILE_DIR/perf-report.txt"
    perf report -i "$PROFILE_DIR/perf.data" --stdio --no-children -g none \
        > "$PROFILE_DIR/perf-report-flat.txt"
    perf report -i "$PROFILE_DIR/perf.data" --header-only > "$PROFILE_DIR/perf-header.txt"
}

# perf stat counts aggregate hardware events for the whole run
# (cycles, instructions, context switches)
# it tells how much work was done, near-zero overhead, no attribution to code
run_stat_only() {
    run_with_omp perf stat -e task-clock,context-switches,cpu-migrations,cycles,instructions \
        -o "$PROFILE_DIR/perf-stat.txt" -- "$BIN" "${COMMON_ARGS[@]}" --force \
        --output-dir "$PROFILE_DIR/stat-output" 2>&1 | tee "$PROFILE_DIR/perf-stat-run.log"
}

case "$MODE" in
    all) run_warmup; run_clean_repetitions; run_stat_only; run_profile_only ;;
    clean-only) run_warmup; run_clean_repetitions ;;
    stat-only) run_stat_only ;;
    profile-only) run_profile_only ;;
esac
echo "Profile saved under: $PROFILE_DIR"

if [[ "$MODE" == all || "$MODE" == clean-only ]]; then
    python3 "$ROOT_DIR/solver/python/bench_report.py" "$PROFILE_DIR"
fi
