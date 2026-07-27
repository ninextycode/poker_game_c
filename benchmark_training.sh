#!/usr/bin/env bash

set -euo pipefail

ROOT_DIR=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
cd "$ROOT_DIR"

usage() {
    cat <<'EOF'
Usage: ./benchmark_training.sh [--deal-samples N]

Options:
  --deal-samples N   Number of complete deals to train (default: 2500000).
  --iterations N     Alias for --deal-samples, matching the solver CLI.
  -h, --help         Show this help.

The command-line value takes precedence over DEAL_SAMPLES and ITERATIONS.
EOF
}

CLI_DEAL_SAMPLES=
CLI_DEAL_SAMPLES_SET=false
while (( $# > 0 )); do
    case "$1" in
        --deal-samples|--iterations)
            if (( $# < 2 )); then
                echo "error: $1 requires a value" >&2
                usage >&2
                exit 2
            fi
            CLI_DEAL_SAMPLES=$2
            CLI_DEAL_SAMPLES_SET=true
            shift 2
            ;;
        --deal-samples=*|--iterations=*)
            CLI_DEAL_SAMPLES=${1#*=}
            CLI_DEAL_SAMPLES_SET=true
            shift
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        *)
            echo "error: unknown argument: $1" >&2
            usage >&2
            exit 2
            ;;
    esac
done

BUILD_DIR=${BUILD_DIR:-build}
BIN="$BUILD_DIR/bin/hollow_mccfr_track_postflop_solver_exec"
# One deal sample now runs both target-player traversals in the heads-up workload.
# 2.5M samples therefore remains comparable with the historical 5M-traversal profiles.
if [[ "$CLI_DEAL_SAMPLES_SET" == true ]]; then
    DEAL_SAMPLES=$CLI_DEAL_SAMPLES
else
    DEAL_SAMPLES=${DEAL_SAMPLES:-${ITERATIONS:-2500000}}
fi
STACK=${STACK:-20}
THREADS=${THREADS:-16}
SEED=${SEED:-1}
PROFILE_ROOT=${PROFILE_ROOT:-profiles}
CLEAN_RUNS=${CLEAN_RUNS:-3}

if [[ ! "$DEAL_SAMPLES" =~ ^[1-9][0-9]*$ ]]; then
    echo "error: deal samples must be a positive integer: $DEAL_SAMPLES" >&2
    exit 2
fi

if ! command -v perf >/dev/null 2>&1; then
    echo "error: perf is not installed or is not on PATH" >&2
    exit 1
fi

if [[ ! -x /usr/bin/time ]]; then
    echo "error: /usr/bin/time is not installed" >&2
    exit 1
fi

cmake -S . -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE:STRING=Release

cmake --build "$BUILD_DIR" \
    --target hollow_mccfr_track_postflop_solver_exec \
    --config Release -j16

FLOP=${FLOP:-As6h7c}
CLUSTERS=${CLUSTERS:-data/clusters}
EQUITY_DATA=${EQUITY_DATA:-data/final_mph}

if [[ ! -d "$CLUSTERS" ]]; then
    echo "error: clusters directory does not exist: $CLUSTERS" >&2
    exit 1
fi

if [[ ! -d "$EQUITY_DATA" ]]; then
    echo "error: equity-data directory does not exist: $EQUITY_DATA" >&2
    exit 1
fi

STAMP=$(date +%Y%m%d-%H%M%S)
PROFILE_DIR="$PROFILE_ROOT/hollow-postflop-$STAMP"

# Plain mkdir deliberately fails rather than reusing an existing profile directory.
mkdir "$PROFILE_DIR"

COMMON_ARGS=(
    --iterations "$DEAL_SAMPLES"
    --flop "$FLOP"
    --stack "$STACK"
    --clusters "$CLUSTERS"
    --mp
    --equity-data "$EQUITY_DATA"
    --seed "$SEED"
)

PERF_ARGS=(
    "${COMMON_ARGS[@]}"
    --output-dir "$PROFILE_DIR/solver-output"
)

{
    echo "captured_at=$(date --iso-8601=seconds)"
    echo "binary=$BIN"
    echo "deal_samples=$DEAL_SAMPLES"
    echo "expected_target_traversals=$((DEAL_SAMPLES * 2))"
    echo "threads=$THREADS"
    echo "flop=$FLOP"
    echo "stack=$STACK"
    echo "clusters=$CLUSTERS"
    echo "equity_data=$EQUITY_DATA"
    echo "clean_runs=$CLEAN_RUNS"
    echo "seed=$SEED"
    printf "command="
    printf "%q " "$BIN" "${PERF_ARGS[@]}"
    printf "\n"
} > "$PROFILE_DIR/metadata.txt"

OMP_WAIT_POLICY=${OMP_WAIT_POLICY:-PASSIVE} \
OMP_DYNAMIC=${OMP_DYNAMIC:-FALSE} \
OMP_NUM_THREADS="$THREADS" \
OMP_PLACES=${OMP_PLACES:-cores} \
OMP_PROC_BIND=${OMP_PROC_BIND:-close} \
perf record \
    -F 499 \
    -e cycles:u \
    --call-graph dwarf,8192 \
    -o "$PROFILE_DIR/perf.data" \
    -- "$BIN" "${PERF_ARGS[@]}" \
    2>&1 | tee "$PROFILE_DIR/run.log"

OMP_WAIT_POLICY=${OMP_WAIT_POLICY:-PASSIVE} \
OMP_DYNAMIC=${OMP_DYNAMIC:-FALSE} \
OMP_NUM_THREADS="$THREADS" \
OMP_PLACES=${OMP_PLACES:-cores} \
OMP_PROC_BIND=${OMP_PROC_BIND:-close} \
perf stat \
    -e task-clock,context-switches,cpu-migrations,cycles,instructions \
    -o "$PROFILE_DIR/perf-stat.txt" \
    -- "$BIN" "${PERF_ARGS[@]}" --force \
    2>&1 | tee "$PROFILE_DIR/perf-stat-run.log"

perf report \
    -i "$PROFILE_DIR/perf.data" \
    --stdio \
    > "$PROFILE_DIR/perf-report.txt"

perf report \
    -i "$PROFILE_DIR/perf.data" \
    --stdio \
    --no-children \
    -g none \
    > "$PROFILE_DIR/perf-report-flat.txt"

perf report \
    -i "$PROFILE_DIR/perf.data" \
    --header-only \
    > "$PROFILE_DIR/perf-header.txt"

TIMING_REPORT="$PROFILE_DIR/clean-run-times.txt"
: > "$TIMING_REPORT"

for ((run = 1; run <= CLEAN_RUNS; ++run)); do
    CLEAN_ARGS=(
        "${COMMON_ARGS[@]}"
        --output-dir "$PROFILE_DIR/clean-run-$run-output"
    )

    echo "Starting clean run $run of $CLEAN_RUNS"
    OMP_WAIT_POLICY=${OMP_WAIT_POLICY:-PASSIVE} \
    OMP_DYNAMIC=${OMP_DYNAMIC:-FALSE} \
    OMP_NUM_THREADS="$THREADS" \
    OMP_PLACES=${OMP_PLACES:-cores} \
    OMP_PROC_BIND=${OMP_PROC_BIND:-close} \
    /usr/bin/time \
        -f "run=$run elapsed_seconds=%e" \
        -a -o "$TIMING_REPORT" \
        -- "$BIN" "${CLEAN_ARGS[@]}"
done

AVERAGE_SECONDS=$(awk -F '[ =]' '{ total += $4 } END { printf "%.6f", total / NR }' "$TIMING_REPORT")
AVERAGE_DEALS_PER_SECOND=$(awk -v deals="$DEAL_SAMPLES" -v seconds="$AVERAGE_SECONDS" \
    'BEGIN { printf "%.2f", deals / seconds }')
echo "average_elapsed_seconds=$AVERAGE_SECONDS" >> "$TIMING_REPORT"
echo "average_deals_per_second=$AVERAGE_DEALS_PER_SECOND" >> "$TIMING_REPORT"

echo "Clean-run timing report:"
cat "$TIMING_REPORT"

echo "Profile saved under: $PROFILE_DIR"
