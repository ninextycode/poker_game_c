#!/usr/bin/env bash
# Sweep samples-per-sync x merge-groups with benchmark_training.sh and print a table.
# Builds once, then runs every cell with --clean-only --no-build on the same binary.
#
# Usage: ./benchmark_matrix.sh [--timing] [--threads N] [--clean-runs N]
#                              [--batches "32 64 128"] [--groups "8 16 24"]
set -euo pipefail
ROOT_DIR=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
cd "$ROOT_DIR"

TIMING_FLAG=()
THREADS=8
CLEAN_RUNS=5
BATCHES="32 64 128"
MERGE_GROUP_LIST="8 16 24"  # not GROUPS: that is a bash builtin

while [[ $# -gt 0 ]]; do
    case "$1" in
        --timing) TIMING_FLAG=(--timing); shift ;;
        --threads) THREADS=$2; shift 2 ;;
        --clean-runs) CLEAN_RUNS=$2; shift 2 ;;
        --batches) BATCHES=$2; shift 2 ;;
        --groups) MERGE_GROUP_LIST=$2; shift 2 ;;
        -h|--help) sed -n '2,6p' "$0"; exit 0 ;;
        *) echo "unknown option: $1" >&2; exit 2 ;;
    esac
done

STAMP=$(date +%Y%m%d-%H%M%S)
MATRIX_DIR="profiles/matrix-$STAMP"
mkdir -p "$MATRIX_DIR"
CELLS="$MATRIX_DIR/cells.txt"
: > "$CELLS"

echo "matrix: threads=$THREADS batches=[$BATCHES] groups=[$MERGE_GROUP_LIST] runs=$CLEAN_RUNS ${TIMING_FLAG[*]:-}"
echo "cells list: $CELLS"

first=true
for batch in $BATCHES; do
    for groups in $MERGE_GROUP_LIST; do
        build_flag=(--no-build)
        if [[ "$first" == true ]]; then build_flag=(); first=false; fi
        echo "=== cell batch=$batch groups=$groups"
        out=$(./benchmark_training.sh --clean-only "${TIMING_FLAG[@]}" "${build_flag[@]}" \
            --threads "$THREADS" --clean-runs "$CLEAN_RUNS" \
            --samples-per-sync "$batch" --merge-groups "$groups" 2>&1 | tee /dev/stderr)
        profile=$(grep -o 'Profile saved under: .*' <<<"$out" | awk '{print $NF}')
        echo "$batch $groups $profile" >> "$CELLS"
    done
done

echo
echo "=== matrix summary ($MATRIX_DIR)"
python3 - "$CELLS" <<'PY'
import json, re, statistics, sys
from pathlib import Path

rows = []
for line in Path(sys.argv[1]).read_text().split("\n"):
    if not line.strip():
        continue
    batch, groups, profile = line.split()
    rep = json.load(open(Path(profile) / "report.json"))
    s, d = rep["series"], rep["derived"]
    # imbalance split lines exist only in the timing build logs
    imb, wake = [], []
    for log in sorted(Path(profile).glob("clean-run-*.log")):
        m = re.search(r"worker imbalance ([\d.]+) s, barrier/wake overhead ([\d.]+) s", log.read_text())
        if m:
            imb.append(float(m.group(1))); wake.append(float(m.group(2)))
    rows.append((
        int(batch), int(groups),
        s["run_wall_time_s"]["median"], s["run_wall_time_s"]["min"], s["run_wall_time_s"]["max"],
        d["target_traversals_per_second"],
        d.get("reduction_share_pct"), d.get("parallel_efficiency_pct"),
        statistics.median(imb) if imb else None, statistics.median(wake) if wake else None,
        profile,
    ))

rows.sort(key=lambda r: r[2])
def f(x, w=7, p=3):
    return f"{x:{w}.{p}f}" if isinstance(x, float) else f"{'n/a':>{w}}"
print(f"{'batch':>5} {'grp':>4} {'run_med':>7} {'min':>7} {'max':>7} {'targets/s':>10} "
      f"{'red%':>5} {'eff%':>5} {'imbal_s':>7} {'wake_s':>7}  profile")
for r in rows:
    print(f"{r[0]:5d} {r[1]:4d} {f(r[2])} {f(r[3])} {f(r[4])} {r[5]:10.0f} "
          f"{f(r[6],5,1)} {f(r[7],5,1)} {f(r[8])} {f(r[9])}  {r[10]}")
PY
