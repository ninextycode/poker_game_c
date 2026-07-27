# Implementation prompt — Phase 6 (persistent OpenMP region + batching) and Phase 7 (sharded reduction)

You are implementing Phases 6 and 7 of `performance_improvement_plan.md` in the
`game_model_c` repository (parallel hollow MCCFR postflop solver, C++23, OpenMP,
GCC/libgomp). Read §13, §14, §18, §19, §22 and §23 of that plan first, then read
this document — where the two disagree, **this document wins**, because it was
written against the current tree and corrects several stale statements in the plan.

---

## 0. Working agreements (from `AGENTS.md`, non-negotiable)

- Language standard C++23. Configure with `-DCMAKE_BUILD_TYPE:STRING=Release`,
  build with `--config Release -j16`.
- **Ask before rebuilding or running tests.** Do not silently launch long builds
  or 2.5M-deal benchmark runs; propose the command and wait.
- **Never edit `CMakeLists.txt` without an explicit request.** New test files
  under `solver/src/test/*.cpp` are globbed automatically (`test_solver` target,
  GTest), so no build-file edits should be necessary.
- Never edit files via `sed`/shell text manipulation.
- Preserve comments that explain algorithm/computation intent (e.g. the CFR+
  ordering commentary in `finalizeActivePlayerFrame`).
- Avoid unnecessary `static_cast` and unnecessary `const` on locals; prefer
  `data[i]` over `data[static_cast<size_t>(i)]`.
- Keep changes scoped: Phase 6 and Phase 7 only. Do **not** start Phase 8 slabs,
  do not change the poker abstraction, do not change CFR+ math.

---

## 1. Ground truth: what actually exists today

Read these before writing code:

- `solver/src/solver/mccfr/parallel_mccfr.cpp` — `ParallelHollowMCCFR::run()`
  (the cycle loop), `accumulateUpdateRecords()`, and the whole
  `ParallelHollowMCCFRWorker` traversal.
- `solver/include/solver/mccfr/parallel_mccfr.h` — `UpdateRecord`,
  `StrategyDelta`, `Stats`, worker state.
- `solver/include/solver/mccfr/bucketed_cfr_data.h`,
  `solver/src/solver/mccfr/bucketed_cfr_data.cpp` — `BucketedCFRData`,
  `findRegret`, `tryEmplaceRegret`, `buildFlatRegretMap`, `importFlatRegretMap`.
- `solver/include/solver/mccfr/hollow_mccfr_define.h` —
  `using ActionBucket = gtl::flat_hash_map<CardsClusterKey, RegretData>;`
- `solver/include/solver/straregy_key/action_key_registry.h` — `ActionId` is a
  dense `uint32_t`; bucket count == registry size, fixed at tree build.
- `extern/game_algorithms/src/abstract/regret_data/regret_data.cpp` — CFR+
  clamping lives in `RegretData::accumulateRegretDelta` (`+=` then `max(0.0, ·)`).
- `solver/src/exec/hollow/mccfr_track_postflop.cpp` — CLI, timing output, and
  the `--seed` / `--mp` / `--save-every` options.
- `benchmark_training.sh` — the benchmark harness (Release build, `perf record`,
  N clean timed runs, profile directory layout).

The current parallel structure (`run()`), in words:

1. `n_preflops_per_worker_per_cycle = 1`, `n_threads = omp_get_max_threads()`.
2. Workers are persistent (`workers_` member, created on first `run()`).
3. Per cycle: one `#pragma omp parallel for schedule(static, 1)` over at most
   `n_threads` deals; thread `t` executes deal `t` and publishes
   `worker.getUpdateRecords()` (a **non-owning span into the worker's own pool**)
   into `updates_this_cycle[t]`.
4. After the region closes, the main thread serially calls
   `accumulateUpdateRecords()` on each span in cycle order while every worker sleeps.
5. `global_training_index_ += n_this_cycle`, repeat.

For 2.5M deals at 16 threads this is ~156k fork/join + serial-reduction cycles.

---

## 2. Corrections to the plan you must apply

These are review findings against the current tree. Fold them into the plan
document as part of your deliverable (§8 below).

**2.1 — Task 6.0 is partially done already.** `ParallelHollowMCCFR::Stats`
already provides `traversal_compute_time_s`, `updates_accumulation_time_s`,
`records_accumulated`, `strategy_entries_created`, `strategy_entries_updated`,
and `mccfr_track_postflop.cpp` already prints the traversal/accumulation split.
What is genuinely missing: batch/partial-batch counters, per-worker record-pool
growth and retained capacity, per-bucket (per-`ActionId`) record counts, and a
distinction between *wall time of the traversal phase* (which includes barrier
wait and load imbalance) and *actual per-thread busy time*. Fix the todo table
rather than re-implementing what exists.

**2.2 — The §19 determinism premise is stale, and this matters a lot.** §19 drops
bitwise differential acceptance because "the solver's master RNG is seeded from
`random_device` with no seed plumbing". That is no longer true: the executable
has `--seed`, `ParallelHollowMCCFR` takes `optional<uint64_t> master_seed`,
`seed_maker_` derives per-worker `action_rng_seed` / `card_sampler_seed` in
worker-index order, `schedule(static, 1)` assigns deal `i` to thread `i`
deterministically, and reduction runs in cycle order. **The current
implementation is very likely bitwise reproducible for a fixed seed and fixed
thread count.** `benchmark_training.sh` already passes `--seed 1`.

Before anything else, verify this empirically (Step 0 below). If it holds, you
get a far cheaper and far stronger acceptance test than exploitability for the
parts of this work that are supposed to be behaviour-preserving. Do not treat
§19's TBD exploitability protocol as a blocker for those parts; use it only
where bit-exactness is genuinely unavailable.

**2.3 — Phase 6.1 alone will probably deliver ≈0% throughput.** libgomp keeps a
thread pool, so repeated `parallel for` regions do not respawn threads; the
per-cycle cost is a fork/join barrier pair plus waking/sleeping workers. A
persistent region replaces that with an explicit barrier pair — which under
`OMP_WAIT_POLICY=PASSIVE` also sleeps. Expect context switches to stay roughly
flat at batch size 1. **The load-bearing parts of this work are 6.2 (fewer
synchronizations) and Phase 7 (workers stop idling during reduction), not 6.1.**
6.1's real value is that it is the structural prerequisite for both. Say this in
your report; if §13.4's "context switches fall substantially" cannot be met at
batch size one, report the measurement and propose amending the gate — do not
chase the number.

**2.4 — Add a wait-policy axis that the plan omits.** §13.3 fixes
`OMP_WAIT_POLICY=PASSIVE` forever, but PASSIVE was chosen when there were ~5M
tiny cycles. Once batching cuts synchronizations by 8–32×, a bounded spin may
win. Once the exploratory batch sweep exists, run one small matrix over
`OMP_WAIT_POLICY=PASSIVE` vs `ACTIVE`, and over `GOMP_SPINCOUNT` (e.g. `10000`,
`300000`) at the best batch size. Report; change no defaults without approval.

**2.5 — Order-preserving sharding makes Phase 7 bit-exact for free.** §14.4
assumes sharded reduction must accept cross-deal same-key reordering. It does
not have to. All records for one `(action_id, cards_key)` live in exactly one
`ActionBucket`, therefore in exactly one shard, therefore are applied by exactly
one reducer. If each reducer applies its records in the same total order the
serial reducer would have used (worker-major, then record order within a
worker), then for every key the *subsequence* of updates is applied in the
*identical* order, with identical floating-point operation order and identical
clamping points. Different keys are independent. The result is bit-identical to
serial reduction.

Consequences: (a) design the partition to preserve that order — it costs
nothing; (b) Phase 7 can be accepted by bitwise comparison, not exploitability;
(c) the shard→thread assignment does **not** affect the result, so you may
schedule shards dynamically for load balance without losing determinism.

**2.6 — Record-span lifetime is a real hazard for batching.**
`worker.getUpdateRecords()` returns `span(update_records_.data(), n_update_records_)`.
`resetWorker()` sets `n_update_records_ = 0` and subsequent `emplace_back` /
`StrategyDelta::resize` can reallocate. Today this is safe only because each
worker runs exactly one deal per cycle and the spans are consumed before the
next cycle. Naive batching (`samples_per_worker_per_sync > 1`) would make the
worker overwrite and reallocate its own pool between deals in the same batch,
producing dangling spans and lost/duplicated updates. The fix: the record pool
must be reset **once per synchronization**, not once per deal, and must grow
append-only across the deals of a batch. Keep the debug per-deal uniqueness set
(`deal_keys_debug_`) resetting **per deal** — key repetition across deals within
a batch is legal and expected.

**2.7 — There is no duplicate-merging step to preserve.** §10.4's "per-deal
aggregation boundaries" are automatic in the current code: records are unique
within a deal (asserted in debug) and are applied one at a time with clamping
between them. Do not invent a merge step; just preserve record order.

**2.8 — `action_id % n_shards` is not obviously the right partition.** It
maximises the chance that two concurrently-written `ActionBucket` headers share
a cache line (adjacent `ActionId`s land on different shards). This only matters
during the insert-heavy cold-start phase — steady-state accumulation writes into
each map's separately-allocated slot storage, not the header. Do not
pre-optimize: implement modulo first, and only try block-cyclic assignment
(block ≥ one cache line worth of `ActionBucket` objects) if the profile shows
it. The dominant concurrency cost during cold start is expected to be allocator
arena contention from concurrent `RegretData` construction (§14.0), so measure
that first.

**2.9 — `benchmark_training.sh` collects no `perf stat`.** §4.1, §13.4 and
§14.6 acceptance all reference context switches, migrations, IPC and task clock,
but the script only runs `perf record` + timed runs. Add one
`perf stat -e task-clock,context-switches,cpu-migrations,cycles,instructions`
invocation to the script (writing `perf-stat.txt` into the profile directory)
before you claim anything about context switches.

---

## 3. Invariants that must not break

1. Exact work counts: `run(n)` executes exactly `n` complete deal samples, each
   running one target traversal per alive player (2 here). A deal is never split
   across synchronization cycles.
2. Deal→hand scheduling stays `current_training_idx % n_preflop_hands` with
   `global_training_index_` advancing by executed deals only, across `run()` calls.
3. CFR+ semantics unchanged: `accumulateRegretDelta` (`+=` then clamp to 0) and
   `accumulateStrategyDelta` are called once per record, in record order per key.
4. Traversal reads a read-only CFR snapshot; no traversal may run concurrently
   with any reduction write. Barriers, not locks.
5. Serial path (`run(n, /*parallel=*/false)`) keeps working and stays
   single-worker and deterministic — component tests depend on it.
6. Snapshot format unchanged (`buildFlatRegretMap` / `saveRegretData`), and
   `--continue` still works.
7. Worker objects, frame capacities, RNG streams and record pools stay persistent
   across `run()` calls.

---

## 4. Work order

Do these strictly in order. Stop and report at each **GATE**.

### Step 0 — Reproducibility probe (do this before writing any production code)

Goal: establish whether bitwise differential acceptance is available.

- Run the existing Release binary twice with identical args, fixed `--seed`,
  fixed `OMP_NUM_THREADS`, `--mp`, a small workload (e.g. 200k deals), into two
  output directories.
- `cmp` the resulting `strategy/regret_data_*.bin` snapshots.
- Repeat once with `--mp` off.
- If the files differ, find out why before proceeding (likely candidates: hash
  map iteration order in `buildFlatRegretMap`, or a nondeterministic worker→deal
  assignment). If iteration order is the only difference, define the comparison
  as a key-sorted numeric diff instead of `cmp` and write a tiny comparison
  helper (a test, or reuse `solver/src/exec/evaluate/strategy_vs_strategy.cpp`).

**GATE 0:** report whether bit-exact comparison is available, at which thread
counts, and what the comparison procedure is. This decides the acceptance method
for Steps 2 and 4.

### Step 1 — Finish the §13.0/§18 instrumentation (task 6.0)

Goal: make the traversal/reduction split trustworthy and give Phase 7 its gate
number. No behaviour change.

Extend `ParallelHollowMCCFR::Stats` with:

- `cycles`, `partial_cycles` (a cycle with fewer deals than a full batch);
- `deals_executed`, `target_traversals_executed`;
- `traversal_wall_time_s` (phase wall clock, includes imbalance and barrier wait)
  **and** `traversal_busy_time_s` (sum over threads of actual compute time —
  accumulate per worker into a member, so no false sharing, and sum after);
- `reduction_wall_time_s` (rename/keep `updates_accumulation_time_s` semantics);
- per-worker record-pool stats: peak `n_update_records_`, `update_records_.size()`
  (retained capacity), and a growth-event counter incremented when the pool
  or a `StrategyDelta` vector actually reallocates;
- records per `ActionId`: a `vector<uint64_t>` sized to the registry, filled
  during reduction. This is the input to Phase 7 shard balancing. Guard it
  behind a benchmark/debug switch if it shows up in the profile.

Derived numbers to print in `mccfr_track_postflop.cpp`:

- reduction share = `reduction_wall / (traversal_wall + reduction_wall)`;
- parallel efficiency = `traversal_busy / (traversal_wall * n_threads)`;
- deals per cycle, average records per deal, peak pool bytes per worker.

Measure a full 2.5M-deal run (cold, from empty) **and** a `--continue` run of the
same size on top of the cold result — the cold run front-loads ~840k infoset
inserts into reduction, so the two numbers bracket the real steady-state share.

**GATE 1 (this is the §14.0 Phase 7 gate — evaluate it now, not later):** report
the reduction share for both runs. If it is only a few percent in both, say so
explicitly and recommend deferring Phase 7 until after Phase 8, per §14.0. Do not
implement Phase 7 against a small measured share without approval.

### Step 2 — Persistent parallel region at batch size one (task 6.1)

Goal: pure structural change; identical results, identical work assignment.

Target shape inside `run()` (illustrative, adapt to house style):

```cpp
#pragma omp parallel if (parallel)
{
    size_t worker_idx = omp_get_thread_num();
    while (remaining > 0) {
        size_t n_this_cycle = min(remaining, n_deals_per_cycle);
        if (worker_idx < n_this_cycle) {
            workers_[worker_idx].runAllSeatsOneCardsSample(...);
            updates_this_cycle[worker_idx] = workers_[worker_idx].getUpdateRecords();
        }
        #pragma omp barrier
        #pragma omp single           // implicit barrier on exit
        {
            // reduce spans in worker-major order — same order as today
            // advance global_training_index_, remaining, stats
        }
    }
}
```

Notes:

- Every thread computes `n_this_cycle` from the shared `remaining`, which is only
  written inside `single`; the `single` exit barrier provides visibility, so all
  threads agree on the loop condition and leave the loop together. Never `break`
  asymmetrically between barriers.
- Keep the `if (parallel)` clause so the serial path executes the same code with
  a team of one.
- Workers must be constructed **before** entering the region (they already are).
- `run()` is called once per `--save-every` step, so one team construction per
  call remains; keep checkpoint cadence coarse while benchmarking.
- Phase timing now has to come from inside the region: thread 0 stamps
  `omp_get_wtime()` around the traversal phase, the `single` block times the
  reduction, and each worker accumulates its own busy time.

**GATE 2 acceptance:**

- Bit-exact (or key-sorted-numeric-exact, per GATE 0) equality with the
  pre-change build at the same seed and thread count, `--mp` on and off.
- Median run-only time over ≥3 clean runs does not regress the 6.138 s / ~815k
  targets/s reference (§13.0) by more than 3%.
- `perf stat` context switches reported (expected: roughly unchanged — see 2.3).
- No active-spin regression in the profile.

### Step 3 — Configurable samples per synchronization (task 6.2)

Goal: expose the knob, sweep it, change no default.

- Add `samples_per_worker_per_sync` as a member with a setter (or constructor
  parameter) on `ParallelHollowMCCFR` — not a hardcoded local. Default stays `1`.
- Add a CLI flag to `mccfr_track_postflop.cpp` (e.g. `--samples-per-sync`) and
  print it in the run header.
- **Apply correction 2.6:** reset the worker record pool once per sync, keep it
  append-only across the batch's deals, keep the per-deal debug uniqueness set
  per deal, and publish one span per worker covering the whole batch (records
  stay in deal order within the worker). Verify no span outlives its pool.
- The final cycle may be partial in two ways now (fewer workers active, and/or a
  worker running fewer than `B` deals). Deal counts must stay exact.
- Report both deals/sync and target traversals/sync (§13.2).

Sweep `1, 2, 4, 8, 16, 32` at 16 threads, ≥3 clean runs each, recording:
throughput per actual target traversal, reduction share, parallel efficiency,
peak per-worker pool bytes and peak RSS, context switches and migrations. Then
run the small wait-policy matrix from correction 2.4 at the best batch size, and
a thread-count sweep (e.g. 8 / 16) at batch 1 and at the best batch size.

**GATE 3:** report the sweep. **Do not change the default batch size** — a
default change needs the multi-seed convergence comparison, which §13.2 defers
until after the Phase 8 re-tune. State that explicitly in the report. Note that
batch > 1 changes the algorithm (more traversals read the same stale snapshot),
so it is not bit-comparable against batch 1 — that is expected, not a bug.

### Step 4 — Sharded reduction (Phase 7), only if GATE 1 justified it

Design, in the order the code should be written:

1. **Narrow the accumulate boundary first.** Reduce Phase 7's contact with
   storage to one function that Phase 8 will later replace wholesale — e.g. a
   single `accumulateRecord(const UpdateRecord&)` on `BucketedCFRData` (or a free
   function taking `BucketedCFRData&` and a record range) that does exactly what
   `accumulateUpdateRecords`'s body does today. Nothing else in the reduction may
   touch map internals — no node handles, no iterator reuse, no key moves.
2. **Shard assignment:** `shard_of(action_id) = action_id % n_shards`, with
   `n_shards` configurable and defaulting to a small multiple of the thread count.
   Buckets are whole; a shard is a set of `ActionId`s.
3. **Partition (inside the traversal phase, per worker, no synchronization):**
   after finishing its deals, each worker bins its own record indices by shard
   into reusable per-worker storage (`vector<vector<uint32_t>>` sized `n_shards`,
   cleared not freed). Preserve emission order within each bin.
4. **Reduce (after the barrier):** distribute shards over threads with
   `#pragma omp for schedule(dynamic)`. For shard `s`, iterate workers in index
   order and, within each worker, its shard-`s` index list in order. This is the
   worker-major total order the serial reducer used → bit-identical (correction 2.5).
   One writer per shard is structural: each shard is claimed by exactly one
   iteration of the `omp for`.
5. **Barrier**, then the next traversal phase.

Watch for:

- `action_buckets_` is a `vector<ActionBucket>` sized at registry build and never
  resized during training — concurrent writers to distinct elements are safe.
  Assert/document that no code path resizes it during `run()`.
- Concurrent `tryEmplaceRegret` allocates two `vector<double>` per new infoset;
  cold start creates ~840k of them. Expect allocator arena contention in the
  profile; report it (Phase 8 removes it, do not fix it here).
- Serialization, metrics and `--continue` iterate all buckets and are unaffected;
  confirm rather than assume.

**GATE 4 acceptance:**

- Bit-exact (or key-sorted-numeric-exact) equality with serial reduction at the
  same seed/thread count. If you deliberately chose a non-order-preserving
  partition, you must justify it and fall back to §19 exploitability — prefer the
  order-preserving design.
- Code review argument for one-writer-per-shard written out explicitly in the
  report; run a thread sanitizer build if it is practical.
- Reduction wall time scales with reducer threads on realistic volumes; report
  the scaling curve and the shard-count sweep.
- Worker wait time (`traversal_wall − traversal_busy/n_threads`) and context
  switches decrease.
- Median run-only time does not regress the reference beyond 3%.
- Record every tuning number as **provisional**: §14.0 says shard counts and
  scaling do not transfer past Phase 8.

---

## 5. Tests to add

GTest, under `solver/src/test/` (globbed into `test_solver` automatically). Keep
them narrow, and make them call production code — never re-implement scheduling
or batching formulas in the test (§17.1).

1. **Exact deal counts and scheduling.** Using a small tree/fixture, drive
   `ParallelHollowMCCFR::run()` serially with counts `1`, `T-1`, `T`, `T+1` and
   non-multiples of `T`; assert `Stats.deals_executed`,
   `target_traversals_executed`, `cycles`/`partial_cycles`, and that
   `run(a); run(b);` matches `run(a+b)` in executed counts and final state.
   (This closes the long-open §0.6 item.)
2. **Batching equivalence of record emission.** With `samples_per_worker_per_sync
   = B`, the multiset and order of update records handed to reduction must equal
   the batch-1 case for the same deals — i.e. batching changes *when* records are
   applied, never *which* records a given deal emits. Assert on the record spans,
   not on timing.
3. **Record-span lifetime under batching.** One cycle where a worker runs several
   deals: assert its published span still covers exactly the records of all deals
   in that batch, in deal order, and that pool reallocation during the batch does
   not invalidate what reduction consumes.
4. **Sharded reduction equivalence.** Build a record set with several records
   sharing one `(action_id, cards_key)` across different deals, plus records
   spanning multiple buckets. Reduce serially and sharded; assert the resulting
   `RegretData` values are *exactly* equal (not within tolerance) — this is the
   test that pins correction 2.5.
5. **Same-key clamping order.** A focused case where clamping order matters
   (a positive delta followed by a large negative one, versus the reverse) that
   fails if a reducer reorders same-key records.

---

## 6. Benchmark protocol

Use `benchmark_training.sh` (extend it with the `perf stat` step from correction
2.9; do not change its defaults otherwise):

```
BUILD_DIR=build-release THREADS=16 SEED=1 CLEAN_RUNS=3 ./benchmark_training.sh --deal-samples 2500000
```

Environment stays `OMP_WAIT_POLICY=PASSIVE OMP_DYNAMIC=FALSE OMP_PLACES=cores
OMP_PROC_BIND=close`, flop `As6h7c`, stack 20bb, clusters `data/clusters`,
equity `data/final_mph`. 2.5M deals = 5M target traversals = the equal-work
reference. Report **median** run-only time over ≥3 clean runs plus the range;
`perf record` wall time is not acceptance timing. Record everything §6.3 asks
for. Ask before launching — each full sweep is many minutes of machine time.

If exploitability evaluation is needed at any point, `benchmark_exploit_eval.sh`
+ `evaluate_strategy_vs_exploit_solver_exec` already exist and consume a training
profile directory; the §19 protocol (workload, repeats, regression threshold) is
still undefined, so propose one before relying on it rather than inventing it
silently.

---

## 7. Explicit non-goals

- No Phase 8 work: no per-bucket slabs, no slot hints, no packed-key snapshot
  migration.
- No asynchronous or lock-free CFR updates; the reduction stays synchronous and
  barrier-separated.
- No default batch-size change, no default wait-policy change, no shard-count
  default blessed as final.
- No allocator swap, no changes to clusters/abstraction/tree shape.
- No pipelining of traversal against reduction (double-buffered cycles). If the
  measurements suggest it, write it down as a proposal; do not build it here.

---

## 8. Deliverables

1. The code changes for Steps 1–4 (Step 4 only if GATE 1 justified it), each step
   in its own commit, with the gate evidence in the commit message.
2. New tests from §5, passing.
3. Benchmark artifacts under `profiles/hollow-postflop-<stamp>/` for each accepted
   step, including `perf-stat.txt`.
4. Updates to `performance_improvement_plan.md`:
   - §0 Phase 6/7 task tables: real statuses (6.0 starts as `[~]`, not `[ ]`);
   - a new §4.x subsection per accepted step, in the style of §4.5–§4.7
     (configuration, wall clock, profile quality, flat-symbol comparison,
     interpretation);
   - one row per accepted step in the §22 benchmark history table;
   - §13.0/§13.4 amended with the measured context-switch reality (2.3) and the
     wait-policy axis (2.4);
   - §14.0/§14.4 amended with the order-preserving-shard result (2.5) and the
     recorded reduction share from GATE 1;
   - §19 amended: the determinism premise is stale (2.2) — state what bitwise
     comparison is actually available and what it was used for;
   - §21 checklist ticked to match;
   - §23 next-slice section rewritten to point at whatever comes next.
5. A short report per gate: what was measured, what was accepted, what was
   refused, and every provisional tuning number flagged as provisional.

## 9. Stop and ask when

- GATE 1 shows a small reduction share (Phase 7 may not be worth doing now).
- Bit-exact comparison turns out to be unavailable (acceptance method changes).
- Any acceptance gate as written in the plan cannot be met and you believe the
  gate is wrong rather than the code.
- A change would require editing `CMakeLists.txt`, changing the snapshot format,
  or touching CFR+ math.
- Before any build, test run, or benchmark run.
