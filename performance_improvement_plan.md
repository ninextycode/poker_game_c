# Parallel Hollow MCCFR Performance Improvement Plan

Status: Phase 4, Phase 5, and Phase 5.5 implemented; Phase 6/7 closed. **Phase 8 slabs landed; Phase 9 multithreading scheduling re-tune done** (§4.14): slab-backed buckets with cards-key-id registries, then 8 threads (one per physical core), dynamic deal assignment, dynamic merge schedule, batch × groups sweep, OpenMP wait-policy check. Current best is **batch 128 / 24 groups on 8 threads at 1.437 s median / 3.48M targets/s** (timing build), 35% below the pre-Phase-8 winner. Traversal runs at 99% parallel efficiency and reduction is 8.5% of run(), so remaining gains are in the traversal code itself (§4.14.6). Production defaults remain batch 1 / serial reduction until the quality comparison. Open: Phase 8 snapshot contract (8.2/8.5), `LazyStageLifecycle` test failure in the registry path. §15.7.3/§15.7.4 are the original slot-map proposal; §15.7.4a describes what was implemented.
Reference date: 2026-10-23
Primary workload: `solver/src/exec/hollow/mccfr_track_postflop.cpp` using `ParallelHollowMCCFR`
Language standard: C++23

## 0. Implementation todo list

Track status here as work lands. `[~]` = in progress, `[x]` = done, `[ ]` = not started.

### Phase 0 — correctness prerequisites (current slice)


| #   | Task                                                                | Status | Notes                                                                             |
| --- | ------------------------------------------------------------------- | ------ | --------------------------------------------------------------------------------- |
| 0.1 | Fix per-thread action RNG progression (`SplitMix64&` ref, not copy) | [x]    | §7.1                                                                              |
| 0.2 | Fix `RegretData::accumulateRegretDelta()` cache invalidation        | [x]    | §7.2; cache subsequently removed by Phase 3 task 3.9                              |
| 0.3 | Execute exactly the requested work-unit count (partial final batch) | [x]    | §7.3; now measured in complete deal samples                                       |
| 0.4 | Replace `preflop_hands_index_` with `sample_cursor_`                | [x]    | §7.4                                                                              |
| 0.5 | Add `run()`-only timing in the postflop executable                  | [x]    | §6.4, §23                                                                         |
| 0.6 | Direct regression tests against production code                     | [~]    | §17.1; direct `RegretData` delta/normalization tests retained                     |
| 0.7 | Rebuild Release and capture corrected passive baseline              | [x]    | §6, §23; captured with Phase 1 run in `profiles/hollow-postflop-20260701-231056/` |




### Phase 1 — low-risk allocation and ownership


| #   | Task                                                       | Status | Notes |
| --- | ---------------------------------------------------------- | ------ | ----- |
| 1.1 | Lazy global `RegretData` via `try_emplace(key, n_actions)` | [x]    | §8.1  |
| 1.2 | Lazy `MCCFRUpdate` construction                            | [x]    | §8.2  |
| 1.3 | `StrategyKey(CardsClusterKey&&, const ActionHistoryKey&)`     | [x]    | §8.3  |
| 1.4 | Cache immutable `ActionHistoryKey` hash                       | [x]    | §8.4  |
| 1.5 | Non-owning `const HollowRoundNode*` traversal frames       | [x]    | §8.5  |
| 1.6 | Scalar instant regret (drop temp vector)                   | [x]    | §8.6  |
| 1.7 | Scalar terminal player-EV APIs                             | [x]    | §8.7  |




### Phase 2 — persistent traversal frames


| #   | Task                                                 | Status | Notes                                                               |
| --- | ---------------------------------------------------- | ------ | ------------------------------------------------------------------- |
| 2.1 | Explicit frame phases (Initialize / Traverse / Finalize) | [x] | §9.1                                                                |
| 2.2 | Player key/strategy computed once per initialization | [x]    | §9.1                                                                |
| 2.3 | Reuse frame capacity across samples                  | [x]    | §9.2                                                                |
| 2.4 | Persistent per-thread worker object                  | [x]    | §9.3; `ParallelHollowMCCFRWorker` replaces `ParallelHollowMCCFRRun` |
| 2.5 | Per-deal `(player, stage)` cards-key cache           | [x]    | §9.4                                                                |
| 2.6 | One board + stage spans                              | [x]    | §9.5; span overloads on hot card/equity APIs                        |
| 2.7 | Normalize into reusable frame storage                | [x]    | §9.6; shared non-allocating utility writes into frame buffer        |
| 2.8 | One worker owns every target traversal for one deal  | [x]    | §9.3; board generation and keys remain thread-local                 |
| 2.9 | Eager four-stage card-key generation per alive hand  | [x]    | §9.4; one river-key lookup yields all four prefix keys              |
| 2.10 | Bit-mask community-card sampler in each worker      | [x]    | §9.5; reset/exclude/sample directly into the fixed board            |
| 2.11 | Retain workers across `run()` calls                 | [x]    | §9.3; checkpoint-sized calls keep frame capacities and RNG streams  |



### Phase 2.5 — deal-owned worker refinement and rebaseline


| #     | Task                                                         | Status | Notes                                                                 |
| ----- | ------------------------------------------------------------ | ------ | --------------------------------------------------------------------- |
| 2.5.1 | Treat a complete deal as the worker/synchronization unit      | [x]    | §9.8; both heads-up target traversals share board and card-key data    |
| 2.5.2 | Keep deal RNG and action RNG inside each persistent worker    | [x]    | §9.3, §9.8                                                           |
| 2.5.3 | Remove redundant worker/traversal state and clarify lifecycle | [x]    | `TraversalFrame`: Initialize / TraverseChildren / Finalize            |
| 2.5.4 | Capture a comparable 5M-target-traversal profile              | [x]    | Two 2.5M-deal repeats captured; §4.7                                  |
| 2.5.5 | Capture a true 5M-deal / 10M-target scaling run               | [x]    | `profiles/hollow-postflop-20260705-165955/`; §4.7                      |




### Phase 3 — append-only per-deal update records


| #   | Task                                                                  | Status | Notes  |
| --- | --------------------------------------------------------------------- | ------ | ------ |
| 3.1 | Prove update-key uniqueness across every target traversal in one deal | [~]    | §10.2; debug duplicate assertions exist; accept via seeded debug-build runs with zero duplicates (differential acceptance dropped, §19) |
| 3.2 | Replace each worker's per-deal hash map with a reusable record pool    | [x]    | §10.1; worker owns `vector<UpdateRecord>` plus logical record count |
| 3.3 | Reduce worker-owned record spans without a `shared_ptr` map handoff    | [x]    | §10.3; coordinator reduces `span<const UpdateRecord>` before worker reuse |
| 3.4 | Preserve per-deal aggregation boundaries and deal reduction order      | [x]    | §10.4; one deal per worker per cycle, spans reduced in cycle order |
| 3.5 | Instrument duplicates, record-pool growth, and reduction time          | [~]    | §10.6; duplicate debug check and run stats exist; growth counters still missing |
| 3.6 | Benchmark the record refactor independently against Phase 2.5          | [~]    | §10.6; July 12 rows captured, but isolated attribution remains incomplete |
| 3.7 | Rewrite `EquityCalc` hot APIs around spans and clean up use            | [x]    | Delivered in Phase 5.5 (§12.7); background in §10.7 |
| 3.8 | Optimize and integrate `LivePlayersIdx` into MCCFR workers             | [~]    | §10.8; solver owns topology and workers use it, dense hot-path cleanup remains |
| 3.9 | Trim `RegretData` to its two persistent sum vectors                    | [x]    | §10.9  |




### Phase 4 — fixed-storage `CardsClusterKey`

> **Note:** The `CardsClusterKey` representation (`array<uint32_t,4>` + observed-stage count, §11.1) was already in place by at least Phase 3. Remaining Phase 4 work was canonical intermediate fixed storage (§11.5) and snapshot compatibility tests (§11.4).


| #   | Task                                       | Status | Notes |
| --- | ------------------------------------------ | ------ | ----- |
| 4.1 | `array<uint32_t,4>` + observed-stage count | [x]    | §11.1; already present before Phase 4 work began |
| 4.2 | Fixed canonical intermediate arrays        | [x]    | §11.5 |
| 4.3 | Snapshot compatibility tests               | [x]    | §11.4; historical array representation, with the later packed-key contract tracked by Phase 8 |



### Phase 5 — dense action IDs and buckets


| #   | Task                                     | Status | Notes |
| --- | ---------------------------------------- | ------ | ----- |
| 5.1 | Precompute action-key interning registry | [x]    | §12.2 |
| 5.2 | Bucketed CFR layout                      | [x]    | §12.3 |
| 5.3 | Load/save compatibility                  | [x]    | §12.5 |




### Phase 5.5 — equity/canonical span and fixed-buffer cleanup


| #     | Task                                                       | Status | Notes   |
| ----- | ---------------------------------------------------------- | ------ | ------- |
| 5.5.1 | Direct HU scalar equity map API                            | [x]    | §12.7.1; `IEquityMap::getEquityFirstPlayer` |
| 5.5.2 | Stage-free terminal equity and worker-owned lazy HU values | [x]    | §12.7.2; one immutable value lookup per reached stage and deal |
| 5.5.3 | `EquityCalc` scalar fallbacks and output-span helper       | [x]    | §12.7.3; `getEquityInto`, scalar fallbacks; `test_equity_calc_span.cpp` |
| 5.5.4 | Fixed-buffer `EquityPrecompute` lookup packing             | [x]    | §12.7.4; `array<uint8_t, 8>` pack in lookup |
| 5.5.5 | `FirstPlayerEquityCache` fixed board-prefix precompute     | [x]    | §12.7.5; `BoardPrefix`; fixed river returns without caching; combo enumeration remains precompute-only |
| 5.5.6 | `CanonicalFormCardsT` span/fixed-buffer overloads          | [x]    | §12.7.6; `HandAndCommunityCards` returns, span inputs, fast indep/dep paths, `cardsToCanonicalFormViaBlockLoop` reference |
| 5.5.7 | Correctness closure and equal-work benchmark                | [x]    | §12.7.7; performance gate accepted at 6.138 s median / 815k targets/s; focused tests closed 2026-07-23 |




### Phase 6 — persistent OpenMP region and batching


| #   | Task                                       | Status | Notes |
| --- | ------------------------------------------ | ------ | ----- |
| 6.0 | Reduction-vs-traversal timing split and batch counters | [x] | §13.0, §18; master-observed phase timing retained for diagnostics and compiled out of production benchmarks with `NTIMING` |
| 6.1 | Persistent `omp parallel` region           | [x]    | §13.1; traversal / reduction phases with explicit barriers |
| 6.2 | Configurable `samples_per_worker_per_sync` | [x]    | §13.2, §13.2.1; per-deal / per-sync reset split implemented |
| 6.3 | Convergence vs batch-size evaluation       | [ ]    | §13.2; default change deferred until after Phase 8 re-tune |




### Phase 7 — sharded synchronous reduction


| #   | Task                                    | Status | Notes |
| --- | --------------------------------------- | ------ | ----- |
| 7.0 | Measure serial-reduction share at the current baseline | [x] | §4.11, §4.13, §14.0; reduction measured at roughly 26% before the final `NTIMING` sweep |
| 7.1 | Partition update records by shard (bucket-based) | [x] | §14.2, §14.3; `partitionRecordsByShard`, `action_id % n_shards` |
| 7.2 | One-writer-per-shard parallel reduction behind a narrow accumulate boundary | [x] | §14.0, §14.3; per-thread stat merge (not per-record critical); opt-in via `--reduction-shards` |
| 7.3 | Preserve per-deal aggregation and CFR+ clamping formulas | [x] | §14.4; deal-order serial path + order-preserving sharded path |
| 7.4 | Focused batching/sharding correctness closure | [x] | `ParallelHollowMCCFR*`: 17 tests from 6 suites passed in final `NDEBUG`/`NTIMING` build, 2026-07-29 |




### Phase 8 — slab-backed action buckets


| #   | Task                                                       | Status | Notes   |
| --- | ---------------------------------------------------------- | ------ | ------- |
| 8.1 | Assert per-bucket homogeneity invariants at registry build | [ ]    | §15.7.1 |
| 8.2 | Packed 128-bit `CardsClusterKey` with observed-stage bits  | [~]    | §15.7.2; representation landed early; empty-key validation and snapshot contract remain |
| 8.3 | Per-bucket regret slabs with cards-key slot maps           | [x]    | §15.7.3 superseded: slabs indexed by dense cards-key ids from a per-(player, stage) `CardsKeyRegistry`, no per-bucket map; §4.14.1 |
| 8.4 | Slot hints in update records                               | [x]    | §15.7.4 superseded: records carry `cards_key_id`, resolved once per player per stage per deal; no hashing in traversal or reduction |
| 8.5 | Snapshot round-trip through packed keys and slabs          | [ ]    | §15.7.5 |
| 8.6 | Isolated equal-work benchmark                              | [x]    | §4.14.1; `findRegret` and key equality gone from the profile |

### Phase 9 — multithreading scheduling re-tune

Scheduling work after the slabs changed the cost balance. Details and all
measurements in §4.14.2 to §4.14.6.

| #   | Task                                                       | Status | Notes   |
| --- | ---------------------------------------------------------- | ------ | ------- |
| 9.1 | Thread count: one worker per physical core                 | [x]    | §4.14.2; 8 threads beat 16 on an 8-core/16-thread CPU; `benchmark_training.sh` default is 8 |
| 9.2 | `--timing` split: busy, imbalance, wake, per-thread busy   | [x]    | §4.14.3; `Stats::traversal_wait_slowest_time_s`, `traversal_busy_time_by_thread_s` |
| 9.3 | Dynamic deal assignment with per-deal RNG seeding          | [x]    | §4.14.3; atomic claim counter, two seeds per deal drawn in deal order |
| 9.4 | Reduction schedule and merge-group balance                 | [x]    | §4.14.4; `schedule(dynamic, 1)` kept, count-balanced groups tried and reverted |
| 9.5 | Batch × merge-group re-tune and OpenMP wait policy         | [x]    | §4.14.5; batch 128 / 24 groups; passive wait kept; `benchmark_matrix.sh` |
| 9.6 | Quality comparison batch 64 vs 128 vs production default   | [ ]    | §19; throughput cannot separate them (<1%) |




## 1. Purpose

This document records the current performance baseline, explains the measured bottlenecks, and defines a staged optimisation plan for the parallel hollow MCCFR postflop solver.

The central finding is that OpenMP active waiting originally hid the application bottlenecks. Setting `OMP_WAIT_POLICY=PASSIVE` removed most OpenMP spin time and exposed the current limiting costs:

- frequent heap allocation and destruction;
- repeated strategy-key construction, copying, hashing, and equality checks;
- repeated canonical-card and cluster lookups;
- atomic `shared_ptr` reference counting in the traversal stack;
- repeated reconstruction of player-node intermediate state;
- extremely fine-grained parallel batches and reductions.

Correctness defects had to be fixed before performance changes could be compared. In particular, the original code replayed per-thread action RNG state, invalidated the wrong `RegretData` cache, rounded requested run counts upward, and advanced the joint-hand cursor in inconsistent units.

## 2. Goals



### 2.1 Correctness goals

- Execute exactly the number of complete deal samples requested by the caller.
- Run one target traversal for every alive player in each deal sample.
- Give each traversal a new, deterministic action-sampling RNG state.
- Visit joint hands and traversing players in a complete, reproducible sequence.
- Invalidate the correct normalized-strategy cache after regret changes.
- Preserve the current external-sampling MCCFR update equations.
- Preserve CFR+ regret-clamping order unless an algorithmic change is explicitly approved.
- Preserve snapshot compatibility unless a migration/versioning plan is added.



### 2.2 Performance goals

- Retain the passive OpenMP baseline or improve it; active waiting must not return as a dominant cost.
- Eliminate avoidable per-node and per-sample heap allocations.
- Construct each player-node strategy key and strategy at most once per traversal visit.
- Remove traversal-time `shared_ptr` reference-count operations.
- Reduce action-history hashing and copying from per-infoset work to initialization-time work.
- Reuse worker scratch capacity across samples.
- Make synchronization frequency measurable and configurable.
- Keep optimisations generic across card-key implementations unless a specialized path is explicitly justified.



### 2.3 Non-goals for the first stages

- Changing the poker abstraction or cluster definitions.
- Specializing the solver around one fixed flop.
- Replacing the two-step canonical-ID/cluster-map architecture globally.
- Introducing asynchronous or lock-free MCCFR updates before the synchronous implementation is correct and measured.
- Changing checkpoint format without compatibility tests.
- Treating a different allocator as a substitute for eliminating avoidable allocations.



## 3. Reference implementation paths

The current training entry point and hot implementation are:

- `solver/src/exec/hollow/mccfr_track_postflop.cpp`
- `solver/include/solver/mccfr/parallel_mccfr.h`
- `solver/src/solver/mccfr/parallel_mccfr.cpp`
- `solver/include/solver/straregy_key/strategy_key.h`
- `solver/include/solver/straregy_key/action_history_key.h`
- `solver/src/solver/strategy_key/action_history_key.cpp`
- `solver/include/solver/straregy_key/cards_cluster_key.h`
- `solver/src/solver/strategy_key/cards_cluster_key.cpp`
- `solver/include/solver/round_cards/canonical_cards_cache.h`
- `solver/src/solver/round_cards/canonical_cards_cache.cpp`
- `extern/game_algorithms/include/abstract/regret_data/regret_data.h`
- `extern/game_algorithms/src/abstract/regret_data/regret_data.cpp`

Reference profiles:

- `[profiles/hollow-postflop-llm.txt](profiles/hollow-postflop-llm.txt)`: original active-wait profile.
- `[profiles/hollow-postflop-passive-llm.txt](profiles/hollow-postflop-passive-llm.txt)`: pre-Phase-1 passive-wait CPU profile (historical).
- `[profiles/hollow-postflop-20260701-231056/](profiles/hollow-postflop-20260701-231056/)`: Phase 1 post-optimization run (`perf.data`, `perf-report.txt`, `metadata.txt`, solver output). Captured via `[benchmark_training.sh](benchmark_training.sh)`.
- `[profiles/hollow-postflop-20260701-234836/](profiles/hollow-postflop-20260701-234836/)`: Phase 2 post-optimization run (same script and workload as Phase 1).
- `[profiles/hollow-postflop-20260705-161306/](profiles/hollow-postflop-20260705-161306/)`: Phase 2.5 first repeat: 2.5M complete deals / 5M target traversals.
- `[profiles/hollow-postflop-20260705-161508/](profiles/hollow-postflop-20260705-161508/)`: Phase 2.5 second repeat. The attempted `--iterations 5000000` script argument was ignored, so this is also 2.5M deals / 5M target traversals.
- `[profiles/hollow-postflop-20260705-165549/](profiles/hollow-postflop-20260705-165549/)`: Phase 2.5 measured baseline: 2.5M deals / 5M targets, plus five clean timing runs.
- `[profiles/hollow-postflop-20260705-165955/](profiles/hollow-postflop-20260705-165955/)`: Phase 2.5 scaling profile: 5M deals / 10M targets, plus five clean timing runs.



## 4. Current performance baseline

The active and passive measurements used the same reference postflop workload. Future baselines must record the exact executable, arguments, commit/worktree identity, thread count, CPU affinity, environment variables, and whether startup/precomputation/checkpoint time is included.

### 4.1 End-to-end and CPU counters


| Metric                 | Active OpenMP waiting | `OMP_WAIT_POLICY=PASSIVE` | Change                        |
| ---------------------- | --------------------- | ------------------------- | ----------------------------- |
| Total elapsed time     | 153.902 s             | 54.668 s                  | 2.82x faster                  |
| Main-loop elapsed time | 142.405 s             | 43.374 s                  | 3.28x faster                  |
| Task clock             | 2,090 s               | 247.9 s                   | 8.43x lower                   |
| Average CPUs utilized  | 13.581                | 4.534                     | Workers sleep instead of spin |
| CPU cycles             | 8.76 T                | 0.983 T                   | 8.91x lower                   |
| Instructions           | 1.52 T                | 1.255 T                   | 17.4% lower                   |
| Instructions per cycle | 0.17                  | 1.28                      | 7.53x higher                  |
| Context switches       | approximately 312 K   | approximately 9.38 M      | approximately 30x higher      |
| CPU migrations         | approximately 2,196   | approximately 161 K       | approximately 73x higher      |


Interpretation:

- Active waiting burned CPU while the main thread reduced update maps and destroyed temporary data.
- Passive waiting fixed the immediate spin problem and is the correct reference configuration for the current implementation.
- The very high passive context-switch count shows that synchronization remains far too frequent. Sleeping workers are repeatedly parked and awakened.
- The passive result is now limited mainly by application work rather than `libgomp`.



### 4.2 Profile quality


| Profile         | Samples | Lost samples |
| --------------- | ------- | ------------ |
| Active waiting  | 715 K   | 3,703        |
| Passive waiting | 121 K   | 0            |


The passive profile has no lost samples and is the primary source for hot-path prioritization.

### 4.3 Active-wait hotspots

The two largest symbols in the active profile are anonymous `libgomp` offsets:


| Symbol                        | CPU sample share |
| ----------------------------- | ---------------- |
| `libgomp.so` offset `0x256c2` | 37.61%           |
| `libgomp.so` offset `0x258a2` | 26.06%           |
| Combined                      | 63.67%           |


Including smaller nearby `libgomp` offsets, OpenMP waiting accounted for roughly 70% of sampled CPU time. This is why application hotspots were difficult to see before passive waiting.

### 4.4 Passive-wait hotspots


| Symbol                                                    | CPU sample share | Primary cause                                        |
| --------------------------------------------------------- | ---------------- | ---------------------------------------------------- |
| `malloc`                                                  | 10.65%           | Vector/map/key/update allocation                     |
| `ParallelHollowMCCFRRun::processPlayerNode()`             | 8.47%            | Repeated key/strategy work and ownership traffic     |
| `_int_free`                                               | 8.01%            | Destruction of vectors, keys, update maps            |
| `cfree`                                                   | 6.72%            | Destruction of vectors, keys, update maps            |
| `ParallelHollowMCCFRRun::processOpponentNode()`           | 4.97%            | Key lookup, sampling, ownership traffic              |
| `ParallelHollowMCCFRRun::processNode()`                   | 4.74%            | `shared_ptr` casts/refcounts and dispatch            |
| `CardsClusterMap::getClusterByKey()`                      | 4.55%            | Stage cluster-map lookups                            |
| `SinglePlayerCanonCache::getCanonicalIdsObservedStages()` | 4.08%            | Intermediate vectors and map lookups                 |
| `SinglePlayerCanonCache::getIntermKeysObservedStages()`   | 3.55%            | Intermediate vectors and key computation             |
| `ActionHistoryKey::getHash()`                                | 3.53%            | Rehashing immutable nested action vectors            |
| `memcmp`                                                  | 3.51%            | Vector-backed key equality                           |
| `_int_malloc`                                             | 3.30%            | Heap allocation internals                            |
| `CardsClusterKey::operator==()`                           | 2.89%            | Vector comparison                                    |
| `memmove`                                                 | 2.27%            | Vector growth/copying                                |
| `operator new`                                            | 1.69%            | Heap allocation                                      |
| `CardsClusterKeyFromCanonCache::getClusterCardsKey()`     | 1.47%            | Full cards-key construction                          |
| `ParallelHollowMCCFRRun::finalizeTopStackNode()`          | 1.45%            | Stack/frame destruction and child-value growth       |
| `strategy_utils::normalizeStrategy()`                     | 1.43%            | Allocating normalized strategy vectors               |
| `CanonicalFormCards::pow52()`                             | 1.41%            | Repeated small exponent computations/calls           |
| `malloc_consolidate`                                      | 1.04%            | Allocator churn/fragmentation                        |
| `libgomp`                                                 | 0.13%            | No longer a direct CPU hotspot under passive waiting |


At least 28.68% is directly attributed to `malloc`, `_int_free`, `cfree`, and `_int_malloc`. Including `new`, `delete`, allocator consolidation, and allocation-related copying, approximately one-third of passive CPU time is associated with dynamic-memory churn.

The named card/action key pipeline accounts for roughly another 20–25% when canonical lookup, cluster lookup, hashing, equality, and comparison symbols are considered together.

### 4.5 Phase 1 post-optimization baseline (2026-07-01)

Captured after Phase 0 correctness fixes and Phase 1 allocation/ownership changes, using `[benchmark_training.sh](benchmark_training.sh)` with `BUILD_DIR=build-release`, `ITERATIONS=5000000`, `THREADS=16`, `FLOP=As6h7c`, `STACK=20`, passive OpenMP settings, and `perf record -F 499 -e cycles:u --call-graph dwarf,8192`.

**Important:** this run combines corrected Phase 0 behavior and Phase 1 optimizations. There is no separate “corrected Phase 0 only” wall-clock measurement; comparisons below use the historical passive profile from §4.4 as the reference point.

#### 4.5.1 Run configuration


| Field             | Value                                                                                     |
| ----------------- | ----------------------------------------------------------------------------------------- |
| Profile directory | `profiles/hollow-postflop-20260701-231056/`                                               |
| Binary            | `build-release/bin/hollow_mccfr_track_postflop_solver_exec`                               |
| Iterations        | 5,000,000 (exact)                                                                         |
| Threads           | 16                                                                                        |
| Flop              | `As6h7c`                                                                                  |
| Stack             | 20 bb                                                                                     |
| Clusters          | `data/clusters`                                                                           |
| Equity data       | `data/final_mph`                                                                          |
| CPU               | 11th Gen Intel Core i7-11800H, 16 logical cores                                           |
| OpenMP            | `OMP_WAIT_POLICY=PASSIVE`, `OMP_DYNAMIC=FALSE`, `OMP_PLACES=cores`, `OMP_PROC_BIND=close` |




#### 4.5.2 Wall-clock and solver counters


| Metric                            | Historical passive (§4.4) | Phase 1 (2026-07-01)         | Change                   |
| --------------------------------- | ------------------------- | ---------------------------- | ------------------------ |
| Main-loop elapsed                 | 43.374 s                  | 38.810 s                     | 1.12× faster (−10.5%)    |
| `ParallelHollowMCCFR::run()` only | not recorded              | 38.242 s                     | —                        |
| Total elapsed (end-to-end)        | 54.668 s                  | ~58.3 s (startup + training) | not directly comparable¹ |
| Traversals                        | 5,000,000 (assumed)       | 5,000,000                    | exact                    |
| Throughput (`run()` only)         | ~115 k/s²                 | 130,487/s                    | +13.2%                   |
| Infosets touched                  | not recorded              | 776,789                      | —                        |
| Actions                           | not recorded              | 1,640,589                    | —                        |
| PosR+/IS                          | not recorded              | 37.57                        | —                        |
| Max regret                        | not recorded              | 3317.27                      | —                        |


¹ Phase 1 startup dominated by data loading: cluster map 6.782 s, equity init 12.664 s, canonical cache 0.040 s, equity cache 0.588 s, tree build 0.001 s.

² Historical throughput estimated as 5,000,000 / 43.374 s.

#### 4.5.3 Profile quality and CPU counters


| Profile            | Samples | Lost samples | Event count (approx.) | Sample window |
| ------------------ | ------- | ------------ | --------------------- | ------------- |
| Historical passive | 121 K   | 0            | 848.8 B cycles        | not recorded  |
| Phase 1            | 105 K   | 0            | 708.1 B cycles        | 60.2 s        |


Phase 1 consumed ~16.6% fewer sampled cycles for the profiled window, consistent with faster training.

#### 4.5.4 Flat-symbol comparison (`perf report --no-children`)

Compare like-for-like using flat overhead (self) symbols. Phase 1 numbers regenerated from `profiles/hollow-postflop-20260701-231056/perf.data`.


| Symbol                                                    | Historical passive          | Phase 1                      | Δ           |
| --------------------------------------------------------- | --------------------------- | ---------------------------- | ----------- |
| `malloc`                                                  | 10.65%                      | 10.33%                       | −0.32 pp    |
| `_int_free`                                               | 8.01%                       | 9.47%                        | +1.46 pp    |
| `cfree`                                                   | 6.72%                       | 8.11%                        | +1.39 pp    |
| `_int_malloc`                                             | 3.30%                       | 4.06%                        | +0.76 pp    |
| `operator new`                                            | 1.69%                       | 1.73%                        | +0.04 pp    |
| **Direct allocator sum**                                  | **31.4%**                   | **34.9%**                    | **+3.5 pp** |
| `ParallelHollowMCCFRRun::processPlayerNode()`             | 8.47%                       | 5.28%                        | −3.19 pp    |
| `ParallelHollowMCCFRRun::processOpponentNode()`           | 4.97%                       | 2.72%                        | −2.25 pp    |
| `ParallelHollowMCCFRRun::processNode()`                   | 4.74%                       | 1.04%                        | −3.70 pp    |
| `ActionHistoryKey::getHash()`                                | 3.53%                       | 0.10%                        | −3.43 pp    |
| `CardsClusterMap::getClusterByKey()`                      | 4.55%                       | 0.10%                        | −4.45 pp³   |
| `SinglePlayerCanonCache::getCanonicalIdsObservedStages()` | 4.08%                       | 5.06%                        | +0.98 pp    |
| `SinglePlayerCanonCache::getIntermKeysObservedStages()`   | 3.55%                       | 4.63%                        | +0.98 pp    |
| `CardsClusterKeyFromCanonCache::getClusterCardsKey()`     | 1.47%                       | 1.65%                        | +0.18 pp    |
| `CardsClusterKey::operator==()`                           | 2.89%                       | 3.56%                        | +0.67 pp    |
| `memcmp`                                                  | 3.51%                       | 4.33%                        | +0.82 pp    |
| `strategy_utils::normalizeStrategy()`                     | 1.43%                       | 1.71%                        | +0.28 pp    |
| `ParallelHollowMCCFRRun::finalizeTopStackNode()`          | 1.45%                       | 0.79%                        | −0.66 pp    |
| `shared_ptr` traversal traffic⁴                           | ~3–4% (call-tree)           | absent from top flat symbols | removed     |
| Per-run `try_emplace` (lazy update)⁵                      | ~1.2% (eager `MCCFRUpdate`) | ~0.7% flat                   | reduced     |


³ Stage-specific cluster lookups now appear separately: flop 1.52%, turn 1.96%, river 2.41% (combined ~5.9%).

⁴ Pre-Phase-1 `shared_ptr<HollowRoundNode>` / `shared_ptr<HollowActionNode>` refcount traffic under `processNode()` and `processPlayerNode()` no longer appears in the Phase 1 top profile.

⁵ Phase 1 uses `try_emplace(key, n_actions)`; flat overhead for the new signature is ~0.71%.

#### 4.5.5 Phase 1 interpretation

**Measured wins (Phase 1 acceptance):**

- Training-only wall time improved by **11.8%** (38.242 s vs 43.374 s reference main loop), meeting the §8.8 working target of 10–20%.
- `ActionHistoryKey::getHash()` dropped from a top hotspot (3.53%) to noise (0.10%) after cached hashes.
- Traversal dispatch/refcount overhead fell sharply: `processNode()` −3.7 pp, combined player/opponent node self overhead −5.4 pp after raw traversal pointers.
- `finalizeTopStackNode()` self overhead halved (−0.66 pp), consistent with scalar instant regret and lighter frame teardown.

**Still dominant after Phase 1:**

- Direct allocator symbols remain ~35% of flat CPU samples; canonical intermediate vectors (`getIntermKeysObservedStages`, `getCanonicalIdsObservedStages`) and key equality (`CardsClusterKey::operator==`, `memcmp`) are now the clearest visible bottlenecks.
- Canonical + cluster path: ~17% combined flat overhead (§4.5.4 footnote 3), up slightly in *share* because removed hotspots no longer dilute the profile.
- Per-traversal update-map insertion and `ActionHistoryKey` copy on `StrategyKey` construction still show up under `malloc` call chains (action-vector copies during `try_emplace`).

**Next optimization priority (Phase 2):** persistent traversal frames and per-sample `(player, stage)` cards-key caching (§9.1–§9.4) to stop repeated canonical/key work within a single traversal visit. **Done — see §4.6.**

### 4.6 Phase 2 post-optimization baseline (2026-07-01)

Captured after Phase 2 persistent traversal frames (`ParallelHollowMCCFRWorker`), using the same `[benchmark_training.sh](benchmark_training.sh)` configuration as §4.5.

#### 4.6.1 Run configuration


| Field             | Value                                                                                     |
| ----------------- | ----------------------------------------------------------------------------------------- |
| Profile directory | `profiles/hollow-postflop-20260701-234836/`                                               |
| Binary            | `build-release/bin/hollow_mccfr_track_postflop_solver_exec`                               |
| Iterations        | 5,000,000 (exact)                                                                         |
| Threads           | 16                                                                                        |
| Flop              | `As6h7c`                                                                                  |
| Stack             | 20 bb                                                                                     |
| Clusters          | `data/clusters`                                                                           |
| Equity data       | `data/final_mph`                                                                          |
| OpenMP            | `OMP_WAIT_POLICY=PASSIVE`, `OMP_DYNAMIC=FALSE`, `OMP_PLACES=cores`, `OMP_PROC_BIND=close` |




#### 4.6.2 Wall-clock and solver counters


| Metric                            | Phase 1 (§4.5) | Phase 2 (2026-07-01) | Change                    |
| --------------------------------- | -------------- | -------------------- | ------------------------- |
| Main-loop elapsed                 | 38.810 s       | 25.603 s             | 1.52× faster (−34.0%)     |
| `ParallelHollowMCCFR::run()` only | 38.242 s       | **25.037 s**         | **1.53× faster (−34.5%)** |
| Traversals                        | 5,000,000      | 5,000,000            | exact                     |
| Throughput (`run()` only)         | 130,487/s      | **199,696/s**        | +53.0%                    |
| Infosets touched                  | 776,789        | 776,323              | −0.06%                    |
| Actions                           | 1,640,589      | 1,639,722            | −0.05%                    |
| PosR+/IS                          | 37.57          | 37.74                | +0.17                     |
| Max regret                        | 3317.27        | 3420.72              | +3.1%                     |


Relative to the historical passive main loop (43.374 s, §4.4), Phase 2 training-only time is **42.3% faster**.

#### 4.6.3 Profile quality and CPU counters


| Profile | Samples | Lost samples | Event count (approx.) |
| ------- | ------- | ------------ | --------------------- |
| Phase 1 | 105 K   | 0            | 708.1 B cycles        |
| Phase 2 | 68 K    | 0            | 433.1 B cycles        |


Phase 2 consumed ~38.8% fewer sampled cycles for the profiled window, consistent with faster training.

#### 4.6.4 Flat-symbol comparison (`perf report --no-children`)

Compare like-for-like using flat overhead (self) symbols. Phase 2 numbers from `profiles/hollow-postflop-20260701-234836/perf.data`.


| Symbol                                                    | Phase 1   | Phase 2    | Δ                                       |
| --------------------------------------------------------- | --------- | ---------- | --------------------------------------- |
| `malloc`                                                  | 10.33%    | 7.77%      | −2.56 pp                                |
| `_int_free`                                               | 9.47%     | 7.32%      | −2.15 pp                                |
| `cfree`                                                   | 8.11%     | 5.27%      | −2.84 pp                                |
| `_int_malloc`                                             | 4.06%     | 6.27%      | +2.21 pp                                |
| `operator new`                                            | 1.73%     | 1.16%      | −0.57 pp                                |
| **Direct allocator sum**                                  | **34.9%** | **~26.8%** | **−8.1 pp**                             |
| `ParallelHollowMCCFRRun::processPlayerNode()`             | 5.28%     | absent     | removed                                 |
| `ParallelHollowMCCFRRun::processOpponentNode()`           | 2.72%     | absent     | removed                                 |
| `ParallelHollowMCCFRWorker::enterPlayerNode()`            | absent    | 1.72%      | new hot path                            |
| `ParallelHollowMCCFRWorker::enterOpponentNode()`          | absent    | 3.28%      | new hot path                            |
| `ParallelHollowMCCFRWorker::normalizeRegretSumStrategy()` | absent    | 2.80%      | replaces allocating `normalizeStrategy` |
| `SinglePlayerCanonCache::getCanonicalIdsObservedStages()` | 5.06%     | 3.29%      | −1.77 pp                                |
| `SinglePlayerCanonCache::getIntermKeysObservedStages()`   | 4.63%     | 1.24%      | −3.39 pp                                |
| `strategy_utils::normalizeStrategy()`                     | 1.71%     | absent     | removed                                 |
| `CardsClusterKey::operator==()`                           | 3.56%     | 5.38%      | +1.82 pp                                |
| `memcmp`                                                  | 4.33%     | 6.15%      | +1.82 pp                                |
| `CardsClusterMap::getRiverClusterByKey()`                 | 2.41%     | 3.39%      | +0.98 pp                                |




#### 4.6.5 Phase 2 interpretation

**Measured wins (Phase 2 acceptance):**

- Training-only wall time improved by **34.5%** vs Phase 1 (25.037 s vs 38.242 s), exceeding the §9.7 working target of 15–30%.
- Repeated per-visit canonical work dropped sharply: `getIntermKeysObservedStages` −3.4 pp, `getCanonicalIdsObservedStages` −1.8 pp, consistent with per-sample `(player, stage)` cards-key caching.
- Old traversal hot spots removed: `processPlayerNode()` / `processOpponentNode()` no longer appear; work moved to one-shot `enterPlayerNode()` / `enterOpponentNode()` under `ParallelHollowMCCFRWorker`.
- Allocating `strategy_utils::normalizeStrategy()` removed; in-frame normalization via `getRegretSum()` + reusable buffer avoids mutating shared `RegretData` strategy caches from worker threads.
- Direct allocator flat share fell ~8 pp (34.9% → ~26.8%).

**Still dominant after Phase 2:**

- `CardsClusterKey::operator==()` and `memcmp` rose in *share* (now ~5.4% + ~6.2%) because CFR hash-map lookups still compare full cluster keys on every frame initialization.
- Cluster map stage lookups (`getRiverClusterByKey`, `getTurnClusterByKey`) remain ~5% combined.
- Per-traversal update-map insertion (`getOrCreateUpdate`, `prepare_insert`) still visible (~2% combined).
- Cache hit/miss counters not yet instrumented (§18); acceptance inferred from profile shape only.

**Next optimization priority (Phase 3):** append-only per-deal update records (§10) to remove the worker's per-deal hash-map work, then fixed-storage `CardsClusterKey` (§11) to cut equality and copy cost on CFR lookups.

### 4.7 Phase 2.5 deal-owned worker baseline (2026-07-05)

Phase 2.5 makes one persistent worker own a complete deal: it samples one board, prepares card keys once for both alive players, runs both target-player traversals, and then publishes the combined update data. In this heads-up workload, 2.5M deal samples therefore execute 5M target traversals and are directly comparable with the earlier 5M-traversal profiles.

Four profiles were captured. The first two (`161306`, `161508`) both contain 2.5M deals / 5M target traversals because the old wrapper ignored the second invocation's `--iterations 5000000` argument. After fixing argument parsing, `165549` repeated the comparable 2.5M-deal workload with five clean timing runs and `165955` captured a true 5M-deal / 10M-target scaling run with five clean timings. The wrapper stores profiled console output in `run.log`, end-to-end clean timings in `clean-run-times.txt`, and flat self-overhead in `perf-report-flat.txt`.

#### 4.7.1 Profiled run timing


| Profile  | Deals | Target traversals | Main loop | `run()` only | Target/s | Notes                                      |
| -------- | ----- | ----------------- | --------- | ------------ | -------- | ------------------------------------------ |
| `234836` | —¹    | 5.0M              | 25.603 s  | 25.037 s     | 199,696  | Phase 2 reference                          |
| `161306` | 2.5M  | 5.0M              | 21.149 s  | 20.668 s     | 241,920  | Initial Phase 2.5 profile                  |
| `161508` | 2.5M  | 5.0M              | 22.060 s  | 21.592 s     | 231,567  | Repeat; attempted 5M wrapper flag ignored  |
| `165549` | 2.5M  | 5.0M              | 19.961 s  | 19.488 s     | 256,568  | Current comparable profile                 |
| `165955` | 5.0M  | 10.0M             | 34.491 s  | 33.973 s     | 294,351  | Corrected 5M-deal scaling profile          |


¹ The Phase 2 executable counted one target traversal per iteration. Its 5M iterations are comparable by target-traversal count, but not by deal ownership.

The profiled process is slower than an unprofiled run, so acceptance timing uses the clean repetitions below rather than `perf record` wall time.

#### 4.7.2 Clean timing repetitions

`ParallelHollowMCCFR::run()` timing is emitted by the executable and excludes cluster/equity loading, tree construction, cache precomputation, metrics, and snapshot writing.


| Workload                | Run 1   | Run 2   | Run 3   | Run 4   | Run 5   | Mean     | Median     | Target/s at mean |
| ----------------------- | ------- | ------- | ------- | ------- | ------- | -------- | ---------- | ---------------- |
| 2.5M deals / 5M targets | 18.570s | 18.727s | 18.643s | 20.372s | 16.129s | 18.488 s | **18.643 s** | 270,443          |
| 5M deals / 10M targets  | 31.181s | 30.902s | 32.520s | 32.776s | 32.468s | 31.969 s | **32.468 s** | 312,799          |


The comparable 5M-target median is **25.5% faster** than Phase 2 (18.643 s vs 25.037 s), with median throughput of 268,197 target traversals/s. The short workload is noisy (16.129–20.372 s; sample standard deviation 1.517 s), so its median is a safer baseline than its best or mean.

Doubling work to 10M target traversals takes 1.729× the mean training time rather than 2× and raises mean throughput by **15.7%**. The profiled longer run still grows the solution from 777,642 to 840,511 infosets (1,642,343 to 1,771,370 actions), so the gain is not caused by processing a smaller final map. It is plausible amortization: later training performs more lookups against already-created infosets and spreads fixed per-run/worker setup over more traversals. It should not be interpreted as a 15.7% algorithmic speedup at equal solver state.

The wrapper's `/usr/bin/time` rows measure the **whole process**, not training alone:


| Workload                | End-to-end runs (s)                      | Mean end-to-end | Mean deals/s |
| ----------------------- | ---------------------------------------- | --------------- | ------------ |
| 2.5M deals / 5M targets | 30.22, 30.59, 30.44, 32.11, 27.93      | 30.258 s        | 82,623       |
| 5M deals / 10M targets  | 43.14, 42.37, 44.17, 44.53, 44.25      | 43.692 s        | 114,437      |


#### 4.7.3 Profile quality


| Profile  | Samples | Lost samples | Event count (approx.) | Full process sample window |
| -------- | ------- | ------------ | --------------------- | -------------------------- |
| `234836` | 68 K    | 0            | 433.1 B cycles        | 36.839 s                   |
| `161306` | 51 K    | 0            | 330.7 B cycles        | 42.707 s                   |
| `161508` | 52 K    | 0            | 328.9 B cycles        | 37.507 s                   |
| `165549` | 49 K    | 0            | 325.6 B cycles        | 41.266 s                   |
| `165955` | 94 K    | 0            | 626.6 B cycles        | 45.618 s                   |


The full-process window includes cluster/equity loading and cache setup, which varied substantially between repeats; use the executable's `run()` timing for training throughput.

#### 4.7.4 Flat-profile interpretation

The corrected 2.5M- and 5M-deal profiles have a stable shape:

- direct allocator symbols (`malloc`, `_int_malloc`, `_int_free`, `cfree`, `operator new`) total **25.8%** at 2.5M deals and **26.3%** at 5M deals; allocation remains the largest combined cost;
- `CardsClusterKey::operator==()` plus `memcmp` rises from **11.7%** to **13.1%** at the longer run, confirming that full key comparison becomes more prominent as the CFR map grows;
- opponent-frame initialization rises from 3.66% to 4.16%, while active-frame finalization remains ~2.7%; call chains attribute much of this work to CFR lookup/equality and `StrategyKey`/`ActionHistoryKey` copying;
- river/turn cluster lookups rise slightly from 2.51%/1.34% to 2.69%/1.52%; canonical-ID generation stays at 2.12%;
- strategy normalization rises from 2.08% to 2.29%; per-deal update-map `prepare_insert` remains ~1.7%;
- startup-only equity-precompute share falls from 2.02% to 1.01% when work doubles, demonstrating why flat percentages and whole-process event counts must not replace run-only timing.

The call graph and flat report agree: Phase 3 should remove the per-sample update hash map and its key/vector allocations; Phase 4 should then compact `CardsClusterKey` equality/storage. Action-history copying during frame-key construction is also visible beneath `malloc`, supporting the later action-bucket design.

### 4.8 Phase 6 persistent-region first attempt (2026-07-26)

Profile `hollow-postflop-20260726-040148` captured the first persistent `omp parallel` implementation (batch size 1, serial reduction, `track_records_per_action_id` still default-on in that build). Three clean runs, 16 threads, seed 1, 2.5M deals / 5M target traversals.

#### 4.8.1 Clean `run()` timing (failed gate)


| Run | `run()` only | Traversal wall | Reduction wall | Reduction share |
| --- | ------------ | -------------- | -------------- | --------------- |
| 1   | 14.189 s     | 4.782 s        | 3.970 s        | 45.4%           |
| 2   | (see `run.log`) | —           | —              | —               |
| 3   | 14.878 s (main-loop row) | —     | —              | —               |


Median **`run()` ≈ 14.2 s** vs the Phase 6 baseline **6.138 s**
(`hollow-postflop-20260723-041158`): **>2× regression**. Together with the
doubled context-switch count below, this is a material failure of the §13.4
mechanism and throughput goals; it does not depend on a fixed percentage
threshold.

Instrumentation reported 156,250 synchronization cycles (16 deals/cycle at batch 1), traversal busy 25.7 s (aggregate worker time), parallel efficiency ~33%.

#### 4.8.2 CPU counters (`perf stat`, run 1)


| Metric            | Phase 6 attempt | Passive baseline (§4.1) |
| ----------------- | --------------- | ----------------------- |
| Context switches  | ~19.5M          | ~9.38M                  |
| CPU cycles        | higher          | 433B (Phase 2 ref.)     |


Context switches **doubled** vs the old fork/join baseline — consistent with extra `omp single` barriers around timers/counters (~9 implicit barriers per cycle) rather than the intended two sync points (§13.1).

#### 4.8.3 Corrective changes (same day, pending re-benchmark)

- Collapse cycle layout to **two team syncs**: explicit barrier after traversal; `#pragma omp master` for serial reduction + counter/timing updates (implicit barrier).
- Per-ActionId record counter removed (was opt-in via `--track-records-per-action-id`).
- Sharded reduction: per-shard stat merge (one `critical` per shard per cycle), not per record.
- Three-bucket wall timing: traversal / reduction / synchronization (must sum to cycle wall on thread 0).

**Next measurement:** repeat `benchmark_training.sh` after rebuild; acceptance remains §13.4 vs 6.138 s and ~9.4M context switches.

### 4.9 Phase 5.5 `NDEBUG` configuration control (2026-07-27)

Profiles `hollow-postflop-20260727-010708` and
`hollow-postflop-20260727-012126` compare the same pre-Phase-6/7 mechanism,
seed-1, 16-thread workload at 2.5M deals / 5M target traversals. The first was
built without `NDEBUG`; the second defined `NDEBUG`.

The non-`NDEBUG` configuration is not merely paying for active `assert`
expressions. It compiles in the per-deal update-key collision test:
`deal_keys_debug_` is cleared for every deal and a `gtl::flat_hash_set`
hash/insert is performed for every emitted active-player update record before
asserting uniqueness. It is therefore an instrumented diagnostic build with
substantial extra traversal work.

| Configuration | Clean `run()` times | Median `run()` | Target k/s | Median traversal | Median update accumulation |
| ------------- | ------------------- | -------------- | ---------- | ---------------- | -------------------------- |
| Without `NDEBUG`; collision test enabled | 8.188, 7.464, 8.156 s | **8.156 s** | **613** | **6.513 s** | **1.627 s** |
| With `NDEBUG`; collision test removed | 6.241, 6.130, 6.071 s | **6.130 s** | **816** | **4.556 s** | **1.562 s** |

Defining `NDEBUG` reduced median `run()` time by **2.026 s / 24.8%** and raised
throughput by **33.0%**. Approximately 1.957 s of the independently computed
median difference is in traversal, consistent with removal of the collision
test; update accumulation changed by only 0.065 s.

The 6.130 s median reproduces the accepted 6.138 s Phase 5.5 baseline within
0.13%. Phase 6/7 production-performance comparisons must therefore verify
`NDEBUG` and use the 6.138 s accepted reference. When the collision test is
intentionally enabled, use 8.156 s as a separate diagnostic reference; do not
chase the `NDEBUG` timing from that configuration.

### 4.10 Phase 6 persistent-region mechanism validation (2026-07-27)

Profile `hollow-postflop-20260727-100714` captures the recovered persistent
OpenMP region with two barriers per serial-reduction cycle, `reduceRecordsFast()`
serial path, batch size one, and serial reduction (`--reduction-shards 0`).
Three clean `ParallelHollowMCCFR::run()` timings, 16 threads, seed 1, `NDEBUG`,
2.5M deals / 5M target traversals.

#### 4.10.1 Clean `run()` timing (mechanism validation, not acceptance)


| Run | `run()` only | Parallel phase | Reduction | Reduction share |
| --- | ------------ | -------------- | --------- | --------------- |
| 1   | 6.444 s      | —              | —         | —               |
| 2   | 6.325 s      | 4.663 s        | 1.659 s   | 26.2%           |
| 3   | 6.293 s      | —              | —         | —               |


Median **`run()` = 6.325 s** (~791k target traversals/s). This confirms the
persistent region and fast serial reducer behave correctly and are in the same
ballpark as the accepted Phase 5.5 reference, but it is **not** a performance
win: the accepted equal-work reference remains **`hollow-postflop-20260723-041158`
at 6.138 s median** (815k targets/s). Treat 6.325 s as the Phase 6
mechanism-validation baseline for batch size one with serial reduction.

Synchronization cycles: **156,250** (16 deals/cycle). Context switches:
**~4.68M** (`perf stat`). Peak worker record count: **27**; peak capacity: **32**.

#### 4.10.2 Interpretation

- The failed first attempt (§4.8, ~14.2 s) is superseded for mechanism purposes.
- Serial reduction still costs ~1.66 s median (~26% of `run()`); further batch-size
  sweeps and optional sharding must be measured against serial reduction at the
  **same** batch size, not against batch-one serial only.
- Do **not** change default batch size or enable sharded reduction from throughput
  alone; exploitability comparison (§19) is required before any default change.

### 4.11 Phase 6 batch-one/serial combined baseline (2026-07-27)

Additional clean `run()` repetitions after parser fixes and sharded-branch repairs:

| Profile | Clean `run()` medians (3 runs each) |
| ------- | ----------------------------------- |
| `hollow-postflop-20260727-104123` | 6.453 s |
| `hollow-postflop-20260727-112053` | 6.493 s |

Combined with the three runs from §4.10 (`100714`), **ten** batch-one/serial
measurements yield a combined median of approximately **6.462 s**
(`run()` only — do not use whole-process elapsed time, which includes equity
loading and is ~16–21 s).

Aggregate characteristics across the recent batch-one/serial profiles:

| Metric | Approximate value |
| ------ | ----------------- |
| Parallel phase median | 4.78 s |
| Serial reduction median | 1.67 s (~26%) |
| Throughput | ~773k targets/s |
| Context switches | ~4.70M |
| Synchronization cycles | 156,250 |

Use **6.462 s** as the current Phase 6 batch-one/serial **comparison point**
for exploratory sweeps. The **accepted Phase 5.5 performance reference remains
6.138 s** (`hollow-postflop-20260723-041158`); 6.462 s confirms mechanism
correctness but is not a performance win.

### 4.12 Phase 6/7 batch-16 sweep and two-barrier sharded reduction (2026-07-28)

After the two-barrier sharded reduction slice (run-scoped reducer statistics,
no timestamp-only barrier), clean `run()` medians at 16 threads, seed 1,
2.5M deals / 5M target traversals:

| Configuration | Median `run()` | Notes |
| ------------- | -------------- | ----- |
| Batch 1, serial (`--reduction-shards 0`) | ~6.462 s | Combined §4.10–§4.11 comparison point |
| Batch 16, serial | ~3.196 s | Fewer synchronization cycles |
| Batch 16, 8 shards | ~2.721 s | Noisy across runs |
| Batch 16, 16 shards | ~2.547 s | Provisional winner before the final §4.13 matrix |

Interpretation:

- **Batch 16 / 16 shards** was the provisional throughput winner at this point;
  the later `NTIMING` matrix in §4.13 supersedes this tuning result.
- The implementation uses **exactly two barriers per synchronization cycle**
  (traverse/partition → reduce → master bookkeeping), with
  `#pragma omp for schedule(static) nowait` for sharded reduction.
- Phase timing (`parallel_phase_wall_s`, `reduction_wall_s`) was temporarily
  unavailable during the barrier refactor and is restored from master-only
  timestamps at the two explicit barriers; validate from benchmark output
  (finite, nonnegative, nonzero on normal performance runs).
- Production defaults remain **batch 1, serial reduction** until
  exploitability comparison (§19).

### 4.13 Phase 6/7 final `NTIMING` matrix and correctness closure (2026-07-29)

The per-cycle phase clocks and timing-only master regions are guarded by
`#ifndef NTIMING`. Production-performance screening was compiled with both
`NDEBUG` and `NTIMING`; the outer `run_wall_s` timer remained enabled. Before
compiling the phase timers out, the master-observed split consistently assigned
roughly **26%** of `run()` wall time to reduction, confirming that parallel
reduction was justified. With `NTIMING`, phase fields are expected to be zero.

Final screen: 16 threads, seed 1, 2.5M deals / 5M target traversals, one
unmeasured warm-up and three clean runs per cell. All matrix values below are
median `ParallelHollowMCCFR::run()` seconds:

| Samples per worker per sync | 8 shards | 12 shards | 16 shards |
| ---------------------------: | -------: | --------: | --------: |
| 8  | 2.848 | 2.634 | 2.518 |
| 12 | 2.578 | 2.643 | 2.357 |
| 16 | 2.563 | 2.523 | 2.274 |
| 20 | 2.553 | 2.257 | 2.379 |
| 24 | 2.359 | 2.279 | 2.369 |
| 28 | 2.485 | 2.434 | 2.390 |
| 32 | 2.546 | **2.196** | 2.350 |

The complete throughput matrix, derived from 5M target traversals per run:

| Samples per worker per sync | 8 shards targets/s | 12 shards targets/s | 16 shards targets/s |
| ---------------------------: | -----------------: | ------------------: | ------------------: |
| 8  | 1,755,618 | 1,898,254 | 1,985,703 |
| 12 | 1,939,488 | 1,891,790 | 2,121,341 |
| 16 | 1,950,839 | 1,981,768 | 2,198,769 |
| 20 | 1,958,480 | 2,215,330 | 2,101,723 |
| 24 | 2,119,542 | 2,193,945 | 2,110,595 |
| 28 | 2,012,072 | 2,054,232 | 2,092,050 |
| 32 | 1,963,865 | **2,276,867** | 2,127,660 |

Top four within the same screening sweep:

| Rank | Batch / shards | Clean runs (s) | Median (s) | Targets/s |
| ---: | -------------- | -------------- | ---------: | --------: |
| 1 | **32 / 12** | 2.189 / 2.196 / 2.251 | **2.196** | **2,276,867** |
| 2 | 20 / 12 | 2.448 / 2.257 / 2.213 | 2.257 | 2,215,330 |
| 3 | 16 / 16 | 2.593 / 2.274 / 2.214 | 2.274 | 2,198,769 |
| 4 | 24 / 12 | 2.205 / 2.279 / 2.406 | 2.279 | 2,193,945 |

Interpretation and closure:

- **Batch 32 / 12 shards** is the final pre-Phase-8 provisional performance
  winner. Its three-run spread was tight (2.189–2.251 s).
- Batch 16 / 16 shards is 3.55% slower by median but is the conservative
  alternative: 256 deals per full cycle instead of 512, 9,766 cycles instead
  of 4,883, and per-worker record capacity 512 instead of 1,024.
- Batch 20 / 12 shards is the lower-staleness alternative using the winning
  shard count. The 2.7% gap to batch 32 / 12 is small enough that no production
  default should be selected before the post-Phase-8 quality comparison.
- The final focused command
  `test_solver --gtest_filter='ParallelHollowMCCFR*'` passed **17 tests from
  6 suites** in 1 ms. Coverage includes the deterministic multi-action-ID,
  multi-worker serial-vs-sharded comparison and the parallel barrier-ordering
  smoke test.
- Every screened configuration executed exactly 2.5M deals and 5M target
  traversals with the expected synchronization-cycle count and one partial
  final cycle.
- Production defaults remain batch 1 / serial reduction. Phase 8 changes
  reduction cost and may move both optima, so re-tune before the quality gate
  and any default change.

### 4.14 Phase 8 slabs and Phase 9 scheduling re-tune (2026-10-18 to 2026-10-23)

Machine: i7-11800H, 8 physical cores / 16 hardware threads (CPU n and n+8
share a core), 24 MB L3. Governor set to `performance` for all sweeps below;
`powersave` with turbo drifts runs by about 10%. All runs: 2.5M deals / 5M
target traversals, seed 1, `NDEBUG`. The `--timing` build costs about 1% and
was used for every diagnosis; its `build-timing/` binary is separate from the
production `build/`.

#### 4.14.1 Slab-backed buckets (equal work, 16 threads, batch 32 / 12 groups)

| Profile | run() median | targets/s | cycles (process) | IPC | ctx switches |
| --- | ---: | ---: | ---: | ---: | ---: |
| 2026-07-29 pre-Phase-8 winner | 2.196 s | 2.28M | 167.1G | 0.98 | 299k |
| 2026-08-27 stage 8 first WIP | 2.480 s | 2.14M | 157.0G | 1.02 | 219k |
| 2026-10-18 `hollow-postflop-20261018-205035` | 1.791 s | 2.79M | 135.7G | 1.12 | 148k |
| 2026-10-18 `hollow-postflop-20261018-210137` (repeat) | 1.813 s | 2.76M | 135.2G | 1.12 | 149k |

- Design as landed differs from §15.7.3/§15.7.4: no per-bucket slot map and no
  slot hints. A `CardsKeyRegistry` per (player, stage) assigns dense cards-key
  ids at startup; the worker resolves ids once per player per stage per deal,
  and slabs are indexed by `(cards_key_id, action)`. Traversal and reduction
  do no hashing.
- `findRegret`/`findRegretValues` (15 to 17% of samples in every earlier
  profile), key equality and `memcmp` are gone. `accumulateData` fell from 6.7%
  to 4.1%. The slab bounds check (`slotRange`) was inlined with an out-of-line
  throw.
- The `Infosets` column reports visited slots (non-zero cumulative strategy or
  positive regret), computed inside the metrics pass after `run()`; the
  executable also prints allocated versus visited slots (908,572 / 773,487).
- Quality unchanged at equal work: Max(R) and total positive regret matched the
  August run to four digits.

#### 4.14.2 Thread count

Default build, batch 32 / 12 groups:

| threads | run() median | min / max | targets/s | busy sum (timing) |
| ---: | ---: | ---: | ---: | ---: |
| 16 | 1.819 s | 1.733 / 1.840 | 2.75M | 17.5 to 18.0 s |
| 8 | 1.576 s | 1.557 / 1.582 | 3.17M | 9.7 to 9.9 s |

Hyperthread siblings share execution units and L2: the busy sum nearly halved
for the same work, so each worker ran almost twice as fast on a core of its
own. Parallel efficiency rose from 74% to 86%. The script default is now 8
threads. Visited infosets and Max(R) change with the thread count (deal to
worker mapping and staleness), so quality comparisons must hold it fixed.

#### 4.14.3 Traversal idle split and dynamic deal assignment

The timing build now reports the traversal idle as two parts: imbalance
(sum over cycles of `threads × max busy − sum busy`, every thread waiting for
the slowest) and the remainder (barrier entry, futex sleep and wake). At 8
threads, batch 32, 12 groups, static chunk of 32 deals per worker:

| | aggregate per run |
| --- | ---: |
| idle in traversal | 1.76 to 1.93 s |
| of which imbalance | 1.41 to 1.55 s |
| of which barrier/wake | 0.35 to 0.39 s |

Imbalance dominated at about 80%, so workers now claim deals one at a time
from an atomic counter (`cycle_deal_counter_`, on its own cache line) instead
of a fixed chunk. Each deal reseeds the worker's action RNG and card sampler
from two seeds drawn per deal, in deal order, from the master RNG in
`initCycleState`; the master RNG is used for nothing else, so the trained
state depends on the deal sequence only, whatever the batch, thread count or
split across `run()` calls (`ParallelHollowMCCFRSchedulingTest` checks 5 deals
against 3 then 2). Records are still merged in worker order, so CFR+ clamping
order within a cycle can differ between runs in the last bits.

Result (batch 32 / 12 groups, 8 threads, timing build): imbalance 1.5 s to
0.19–0.28 s, traversal wall 1.416 s to 1.343 s, efficiency 85.9% to 96.1%,
run() 1.596 s to 1.526 s.

#### 4.14.4 Reduction schedule and merge-group balance

- `schedule(dynamic, 1)` versus `schedule(static)` over the groups, measured
  twice at batch 128 / 24 groups: reduction wall 0.136 / 0.124 s dynamic
  against 0.152 / 0.145 s static. Dynamic kept; the reason is recorded in a
  comment at the pragma.
- Modulo group assignment is unbalanced: max group load / mean = 3.38 at 24
  groups, since a few shallow action ids carry most records (92 action ids
  carry any). A count-based largest-first table brought it to 1.88 and did not
  change the reduction wall (0.127 versus 0.122 s). With 24 groups on 8 threads
  a group only reaches the critical path above 3.0× the mean, and the dynamic
  schedule absorbs the rest. Reverted to modulo; comment at
  `getMergeGroupIndex`. Reduction per record is about 4 ns; the remaining
  50 µs per cycle is dispatch, list visits and the barrier.

#### 4.14.5 Batch × merge-group matrix and OpenMP wait policy

8 threads, timing build, five clean runs per cell, `benchmark_matrix.sh`
(`profiles/matrix-20261022-000746`):

| batch | groups | run() med | traversal | reduction | red % | eff % | idle (imbal + wake) |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 128 | 24 | **1.437 s** | 1.317 s | 0.122 s | 8.5 | 98.9 | 0.11 s |
| 128 | 16 | 1.447 s | 1.312 s | 0.136 s | 9.4 | 98.9 | 0.12 s |
| 64 | 24 | 1.450 s | 1.314 s | 0.136 s | 9.3 | 97.6 | 0.25 s |
| 64 | 16 | 1.464 s | 1.316 s | 0.149 s | 10.2 | 98.0 | 0.24 s |
| 32 | 24 | 1.486 s | 1.327 s | 0.163 s | 10.9 | 95.4 | 0.49 s |
| 128 | 8 | 1.487 s | 1.323 s | 0.164 s | 11.0 | 98.9 | 0.12 s |
| 32 | 16 | 1.493 s | 1.325 s | 0.168 s | 11.3 | 95.3 | 0.50 s |
| 64 | 8 | 1.499 s | 1.328 s | 0.171 s | 11.4 | 97.9 | 0.23 s |
| 32 | 8 | 1.500 s | 1.320 s | 0.180 s | 12.0 | 95.7 | 0.47 s |

- Traversal wall is 1.31 to 1.33 s in every cell: the compute floor of the
  traversal code. Only reduction varies, by 0.06 s. More groups and larger
  batches both help it; 1000 groups (an accidental run) cost 0.2 s more, so the
  optimum lies between 24 and that. Neighbouring cells are within noise.
- Batch 128 / 24 is the throughput configuration; 64 / 24 is within 1% with
  half the staleness per cycle (512 deals, the old 16-thread winner's cycle
  size). The quality comparison (9.6) decides between them.
- OpenMP wait policy at batch 128 / 24: passive 1.452 s, active 1.431 s, spin
  count 300k 1.473 s, places=threads/spread 1.470 s. Active spin raises
  efficiency to 99.4% but is within the spread and keeps all cores hot;
  passive stays the default, with the note in `benchmark_training.sh`.

#### 4.14.6 Where the time is now

run() ≈ 1.44 s = 1.31 s traversal at 99% efficiency + 0.12 s reduction.
From the 2026-10-18 profile the traversal is dominated by the card pipeline at
about 15% (equity precompute 5.7%, equity cache 3.0%, direct cluster cache
3.4%, canonical lookup 2.4%), `normalizeStrategy` 8%, and about 5% in PLT and
virtual accessor calls across the `game_model` / `solver` library boundary
(`getStackTopFrame`, `getCurrentPlayer`, `isTerminal`). These are code
changes, not tuning, and belong in a new phase.

## 5. Current code-path diagnosis

### 5.1 Parallel batch granularity

`ParallelHollowMCCFR::run()` currently sets:

```cpp
size_t n_runs_on_thread_per_join = 1;
```

Each cycle then:

1. allocates a vector of per-run update maps;
2. creates an OpenMP `parallel for`;
3. executes one traversal per worker;
4. leaves the parallel region;
5. serially reduces every per-run update map;
6. destroys all temporary maps and their nested keys/vectors;
7. repeats.

For `R` traversals and `T` threads, this creates approximately `R / T` fork/join/reduction cycles. Passive waiting prevents spinning, but it replaces that spin with millions of context switches.

### 5.2 Repeated player-node work

`processPlayerNode()` is re-entered for the same stack frame before each child and again after each child completes. On every re-entry it currently reconstructs:

- the `CardsClusterKey`;
- the complete `StrategyKey`;
- the action-key copy;
- the combined hash;
- the CFR map lookup;
- the normalized strategy vector.

For a player node with `N` children, most of this work is performed approximately `N + 1` times even though the global CFR data is immutable for the entire parallel batch.

### 5.3 Heap-backed keys

`CardsClusterKey` stores only one to four cluster IDs but owns a `vector<uint32_t>`.

`ActionHistoryKey` owns `RoundActions`, currently an `array<vector<int>, 4>`. Copying an action key can therefore allocate and copy up to four vectors.

`StrategyKey(const CK&, const AK&)` copies both components. A newly returned temporary `CardsClusterKey` is copied instead of moved into the lookup key.

Both key components recompute their hashes by walking their owned vectors.

### 5.4 Canonical/cluster pipeline

For each cards-key construction, the current path creates or grows several temporary vectors:

1. intermediate keys for observed stages;
2. base-52 board coefficients;
3. canonical IDs;
4. cluster IDs;
5. the final vector stored by `CardsClusterKey`;
6. another vector copy when constructing `StrategyKey`.

The same `(player, stage)` cards key is then recomputed at multiple betting nodes during one traversal.

### 5.5 Traversal ownership

Each traversal stack frame owns a `shared_ptr<HollowRoundNode>`. Static pointer casts, stack pushes, and frame destruction increment and decrement atomic reference counts.

The tree is immutable during training and is already owned by the solver root. Traversal frames do not need ownership.

### 5.6 Update storage

Each traversal allocates a `shared_ptr<UpdateData>`, where `UpdateData` is a flat hash map from the full strategy key to two `vector<double>` deltas.

Insertion eagerly constructs both vectors even if the per-run key already exists. Global reduction eagerly constructs a complete `RegretData` temporary before `try_emplace`, even when the global infoset already exists.

At the time of the baseline, `RegretData(int)` initialized five separate vectors, so an unsuccessful insertion attempt was expensive. Phase 3 task 3.9 later reduced the stored object to the two authoritative sum vectors (§10.9).

### 5.7 Board and terminal temporaries

Every run constructs separate community-card vectors for preflop, flop, turn, river, and showdown prefixes.

Fold and showdown terminal processing create complete payoff/equity vectors even though the traversal requests one player's scalar utility.

## 6. Required benchmark discipline

Every phase must use the same reproducible benchmark protocol.

### 6.1 Release build

```bash
cmake -S . -B build-release -DCMAKE_BUILD_TYPE:STRING=Release
cmake --build build-release --config Release -j16
```

Do not compare debug, RelWithDebInfo, and Release results as equivalent baselines.
Also record and verify whether `NDEBUG` is defined: the build-type label alone
does not describe this solver's workload. Without `NDEBUG`,
`ParallelHollowMCCFRWorker` compiles in the per-deal update-key collision test
described in §4.9. Production performance acceptance uses `NDEBUG`; an
instrumented non-`NDEBUG` run is a separate diagnostic configuration.
Also record whether `NTIMING` is defined. Production throughput screens use
`NTIMING`; phase-diagnostic runs omit it and are not interchangeable baselines.

### 6.2 Runtime environment

The current implementation should be benchmarked with at least:

```bash
OMP_WAIT_POLICY=PASSIVE
OMP_DYNAMIC=FALSE
OMP_PLACES=cores
OMP_PROC_BIND=close
```

`OMP_NUM_THREADS` must be recorded explicitly. Benchmark both the physical-core count and selected lower thread counts; more sleeping workers may not improve throughput.

### 6.3 Required benchmark records

Record for every run:

- source revision or worktree label;
- compiler and compiler version;
- build type and relevant flags;
- whether `NDEBUG` and `NTIMING` are defined and which conditional diagnostics are enabled;
- CPU model, NUMA topology, and physical/logical core counts;
- exact CLI arguments;
- exact requested/actual deal-sample counts and derived target-traversal counts;
- random seed;
- OpenMP environment variables;
- precompute time;
- training-only time;
- checkpoint time;
- total elapsed time;
- infosets and actions produced;
- peak resident memory;
- task clock, cycles, instructions, IPC;
- context switches and CPU migrations;
- top CPU symbols;
- allocation count/bytes if an allocation profiler is available.



### 6.4 Timing boundaries

The executable currently includes checkpoint serialization and metric scanning in or around its main-loop timings. Add or retain separate timers for:

1. initialization and data loading;
2. canonical precomputation;
3. equity precomputation;
4. tree construction/loading;
5. `ParallelHollowMCCFR::run()` only;
6. snapshot serialization;
7. metric calculation.

Training throughput must be reported using the `run()`-only timer.

### 6.5 Repetition and script modes

- Build once with Release/`NDEBUG` and a fixed `NTIMING` state; avoid rebuilding between configuration comparisons.
- Run one unmeasured warm-up before measured repetitions.
- Capture **five** clean `run()` timings by default (`CLEAN_RUNS=5`; three minimum).
- Report individual values, median, and range — not only the best result.
- Run `perf stat` and `perf record` **separately** from clean timing repetitions.
  Use `[benchmark_training.sh](benchmark_training.sh)` modes:
  - `--clean-only` — warm-up + repeated clean timings + per-run solver metrics;
  - `--stat-only` — context switches, cycles, instructions, task clock;
  - `--profile-only` — call-graph capture;
  - `--all` — all of the above in sequence (profiling after clean runs).
- Pass `--samples-per-sync` and `--reduction-shards` through to the solver CLI.
- For every configuration record: individual `run()` times; context switches;
  cycles/instructions/task clock; synchronization-cycle count; peak record
  count/capacity and growth events; and final deal, traversal, infoset, and
  action counts. For phase-diagnostic builds without `NTIMING`, also record
  parallel/reduction medians and verify
  `run wall ≈ parallel phase wall + reduction wall`. With `NTIMING`, verify
  those phase fields are zero.
- Warm filesystem caches consistently or explicitly measure cold and warm cases separately.
- Keep CPU frequency/power policy stable.
- Re-profile after every structural phase; do not assume a removed hotspot remains important.



## 7. Phase 0: correctness prerequisites

No optimization benchmark is trustworthy until this phase is complete.

### 7.1 Advance worker action RNG state

Original defect (Phase 0): `ParallelHollowMCCFRRun` copied the per-thread `SplitMix64`. Every traversal handled by one thread started action sampling from the same RNG state.

Phase 0 minimal correction (superseded by Phase 2):

- accept `rng::SplitMix64&` in the run-object constructor;
- store `rng::SplitMix64& rng_`;
- continue passing `thread_rngs[thread_idx]`;
- document that each worker exclusively owns and advances its RNG state.

Longer-term correction: a persistent worker object should own its RNG directly. **Done in Phase 2** — `ParallelHollowMCCFRWorker` owns `action_rng_` by value (§9.3), while its `CardSampler` owns the independent deal RNG.

Tests:

- two consecutive samples on one worker must consume different action random values;
- repeating the complete run with the same seed and deterministic scheduling must reproduce results;
- changing thread count may change the sampling stream, but must not replay the same per-thread prefix for every sample.



### 7.2 Invalidate the correct `RegretData` cache

Original defect: `accumulateRegretDelta()` changed `regret_sum_` but set `cumulative_strategy_uptodate_ = false`.

Required correction:

```cpp
regret_sum_strategy_uptodate_ = false;
```

The cumulative-strategy cache was unaffected by a regret-only update. Phase 3 task 3.9 later removed both normalized caches and their invalidation state entirely (§10.9).

Test:

1. construct non-uniform regret data;
2. call the non-const cached `getRegretSumStrategy()`;
3. apply a regret delta that changes the normalized strategy;
4. call `getRegretSumStrategy()` again;
5. verify that the result reflects the new regrets.



### 7.3 Execute exactly the requested number of work units

Original defect: `run()` rounded `n_runs` upward to a complete OpenMP batch while the caller reported and snapshotted the originally requested count.

Required correction:

- preserve the caller's requested count;
- compute a full-batch count and a final partial-batch size;
- execute `min(batch_size, remaining)` in each cycle;
- size update storage to the current batch;
- advance counters by actual executed work units only;
- when `mp == false`, use one logical worker unless explicitly testing synchronous serial batches.

At the time of the Phase 0 fix, one work unit meant one target-player traversal. After the deal-owned worker refinement in §9.3, one work unit means one complete deal sample and contains `n_alive_players` target traversals. Partial OpenMP batches remain exact in deal-sample units; a deal is never split across synchronization cycles.

Tests:

- requests of `1`, `T - 1`, `T`, `T + 1`, and nonmultiples of `T` execute exactly that many deal samples;
- every deal sample executes each alive target player exactly once;
- snapshot iteration numbers equal actual completed deal samples;
- zero runs either perform no work or are rejected consistently.



### 7.4 Replace the inconsistent joint-hand cursor

The original code divided a local traversal index by `n_alive_players` to choose the joint hand, but advanced `preflop_hands_index_` by raw traversal count. The deal-owned schedule now uses one monotonic `training_index_` per complete deal and selects the joint hand directly from that deal index.

Use one persistent sample cursor:

```cpp
size_t sample_cursor_ = 0;
```

For local batch index `i`:

```cpp
const size_t sample_idx = sample_cursor_ + i;
const size_t alive_player_pos = sample_idx % n_alive_players;
const int player_idx = alive_players_[alive_player_pos];
const size_t hand_idx =
    (sample_idx / n_alive_players) % n_preflop_hands;
```

After the exact batch completes:

```cpp
sample_cursor_ += executed_runs;
```

This makes scheduling independent of OpenMP worker assignment and guarantees that every joint hand is traversed once for each alive player before moving to the next hand.

Tests:

- record `(hand_idx, player_idx)` for a small synthetic range;
- verify complete round-robin coverage across calls with awkward batch sizes;
- verify identical scheduling for `run(a); run(b);` and `run(a + b);` when seeds and algorithmic batch boundaries are held constant.



### 7.5 Phase 0 acceptance gate

- Direct regression tests pass where they exist (`RegretData` cache invalidation).
- Do not accept copy-pasted formula tests that duplicate scheduling or batch logic outside production code.
- Requested traversal count equals actual traversal count (verified by counters/instrumentation or a future integration test).
- No repeated per-thread action RNG prefix.
- No stale normalized regret strategy.
- No more than 5% training-throughput regression relative to the passive reference unless the previous result is proven to have benefited from incorrect behavior.



## 8. Phase 1: low-risk allocation and ownership fixes

This phase should not alter parallel batching or MCCFR mathematics.

### 8.1 Lazy global `RegretData` construction

Replace eager mapped-value construction:

```cpp
try_emplace(key, RegretData(n_actions));
```

with constructor-argument forwarding:

```cpp
const int n_actions = static_cast<int>(update.regret_delta.size());

// Passing constructor arguments lets try_emplace construct RegretData only
// when the infoset is new. Passing RegretData(n_actions) would allocate all
// of its vectors even when the key already exists.
auto [regret_it, inserted] =
    cfr_data.regret_data_.try_emplace(key, n_actions);
```

The explanatory comment is required because an integer passed to a map insertion is otherwise non-obvious.

Measure:

- allocator samples during reduction;
- number of new versus existing global infosets;
- reduction time.



### 8.2 Lazy `MCCFRUpdate` construction

Add a constructor that takes the action count and initializes both delta vectors. Forward the action count through `try_emplace` so the vectors are created only when the per-run key is inserted.

This is most valuable if duplicate complete infosets can occur in one traversal; otherwise it mainly improves clarity and prepares update-storage changes.

### 8.3 Move temporary card keys into `StrategyKey`

Add an overload:

```cpp
StrategyKey(CK&& cards_key, const AK& action_key)
    : cards_key_(std::move(cards_key)),
      action_key_(action_key) {}
```

This moves the newly generated `CardsClusterKey` into the temporary lookup key rather than allocating and copying its vector.

Verification: one focused key test should confirm that lvalue- and rvalue-constructed keys compare and hash equally. Serialization testing is only required if serialization code or key representation changes.

### 8.4 Cache immutable action hashes

`ActionHistoryKey` is immutable after construction. Add a cached `size_t hash_` computed by the constructor and recomputed during deserialization.

`getHash()` should return the cached value.

Do not serialize the cached hash; derive it from the serialized action history to prevent stale or platform-dependent cache values.

Measure:

- `ActionHistoryKey::getHash()` sample share: was 3.53% pre-Phase-1; **0.10% post-Phase-1** (§4.5.4).
- map lookup time;
- `ActionHistoryKey` object size.



### 8.5 Remove traversal-stack ownership

Change the stack frame from:

```cpp
shared_ptr<HollowRoundNode> node;
```

to:

```cpp
// Non-owning: the immutable tree is owned by ParallelHollowMCCFR::root_node_
// and outlives every worker traversal.
const HollowRoundNode* node = nullptr;
```

Push children with `child.get()`.

Use derived `const` pointers after type checks. Do not use `weak_ptr`, because locking it reintroduces atomic ownership traffic.

Tests:

- tree lifetime under normal, exception, and early-return paths;
- traversal output equivalence;
- sanitizers where supported.

Measure:

- atomic refcount symbols beneath `processNode`, `processPlayerNode`, `processOpponentNode`, and `finalizeTopStackNode`;
- those functions' total sample shares.

Post-Phase-1 flat self overhead (§4.5.4): `processNode()` 1.04% (was 4.74%), `processPlayerNode()` 5.28% (was 8.47%), `processOpponentNode()` 2.72% (was 4.97%), `finalizeTopStackNode()` 0.79% (was 1.45%). `shared_ptr` traversal symbols no longer appear in the top flat profile.

### 8.6 Preserve instant-regret semantics without a temporary vector

Retain the conceptual variables while eliminating one heap allocation:

```cpp
const double regret_weight = 1.0;

for (size_t i = 0; i < n_children; ++i) {
    // Equivalent to first storing:
    // instant_regret[i] = children_values[i] - node_value;
    const double instant_regret = children_values[i] - node_value;
    update.regret_delta[i] += instant_regret * regret_weight;
}
```

The named scalar and `regret_weight` preserve the experimentation point. If a future experiment needs a vector-wide transformation, add a dedicated `calculateInstantRegrets()` helper rather than retaining a commented-out implementation.

### 8.7 Scalar terminal utility

Add scalar APIs such as:

```cpp
double getPlayerEV(int player_idx, ... ) const;
```

For folds, return the stored payoff element directly. For two-player showdown equity, calculate only the requested player's result where the equity implementation supports it.

Keep a generic vector-returning fallback for multi-player implementations.

### 8.8 Phase 1 acceptance gate

- One small deterministic solver regression produces the same updates within the existing floating-point tolerance.
- Snapshot testing is required only for changes that touch serialized representation.
- Main-loop time improves measurably beyond run-to-run noise.
- Allocator-related sample share decreases.
- `ActionHistoryKey::getHash()` and shared-pointer atomic traffic decrease substantially.

Working performance target: at least 10–20% lower training-only time than the corrected Phase 0 passive baseline, subject to remeasurement after correctness fixes.

**Phase 1 result (2026-07-01, §4.5):**


| Criterion                        | Target                        | Result                               | Status                                              |
| -------------------------------- | ----------------------------- | ------------------------------------ | --------------------------------------------------- |
| Training-only wall time          | −10% to −20% vs reference     | 38.242 s vs 43.374 s (−11.8%)        | met                                                 |
| `ActionHistoryKey::getHash()` share | substantial decrease          | 3.53% → 0.10% flat                   | met                                                 |
| `shared_ptr` traversal traffic   | substantial decrease          | absent from Phase 1 top flat symbols | met                                                 |
| Direct allocator share           | decrease                      | 31.4% → 34.9% flat                   | not met (share rose as other hotspots were removed) |
| Deterministic regression         | same updates within tolerance | not yet run                          | open                                                |


Phase 1 is accepted on throughput and the targeted hotspot removals. Allocator *share* did not fall because canonical/key work became relatively more visible; Phase 2 addressed that work directly (§4.6).

## 9. Phase 2: persistent traversal frames

This is the highest-value structural traversal change.

### 9.1 Convert traversal to an explicit frame state machine

Each stack frame should retain first-entry results while children are processed:

```cpp
struct TraversalFrame {
    enum class Phase : uint8_t {
        Initialize,
        TraverseChildren,
        Finalize
    };

    const HollowRoundNode* node = nullptr;
    Phase phase = Phase::Initialize;
    double active_player_reach_probability = 1.0;
    size_t sampled_child_idx = 0;

    optional<SKey> strategy_key;
    vector<double> strategy;
    vector<double> child_values;
};
```

Exact representation may evolve with compact keys and inline action arrays, but the lifecycle should be explicit.

#### Initialize phase

For a player node, perform exactly once:

- node-type and player lookup;
- cards-key retrieval;
- strategy-key construction;
- CFR lookup;
- regret normalization or uniform strategy construction;
- child-storage preparation.

For an opponent node, perform exactly once:

- cards/strategy lookup;
- opponent-action sampling;
- selected-child storage.

For a terminal node, calculate the scalar utility and immediately return it to the parent.

#### TraverseChildren phase

- Push only the next required child.
- On child completion, append/store its value.
- Derive the next active-player child index from the number of returned child values.
- Do not reconstruct the key or strategy.

For a player node, retain all child values because regret calculation needs each action value after the expected node value is known.

For an opponent node, retain only the sampled child's scalar value.

#### Finalize phase

- Compute the expected player-node value from the retained strategy and child values.
- Accumulate strategy and regret deltas.
- Emit one update record.
- Return the node value to the parent.



### 9.2 Reuse frame capacity across samples

Calling `vector::clear()` on the stack destroys each `TraversalFrame`, including its nested vector capacities. Instead retain a frame pool:

```cpp
vector<TraversalFrame> frames_;
size_t depth_ = 0;
```

On push:

- reuse `frames_[depth_]` when it exists;
- reset logical fields;
- clear nested vectors without releasing capacity;
- increment `depth_`.

On pop:

- decrement `depth_`;
- do not destroy the retained frame.

After warmup, typical traversal depth and action-vector capacities should require no further frame allocations.

### 9.3 Introduce a persistent worker object

Create one worker per OpenMP thread and store the worker pool on `ParallelHollowMCCFR`, not as a local variable in `run()`. When a call requests more threads than have previously been used, append workers until the pool is large enough; retain unused workers when a later call uses fewer threads. It should retain:

- RNG state;
- `CardSampler` state;
- frame pool and current depth;
- seat-hand storage;
- one five-card board;
- per-stage board views/lengths;
- per-deal cards-key cache shared by every target traversal;
- update-record storage;
- reusable normalization scratch.

Conceptually:

```cpp
class ParallelHollowMCCFRWorker {
public:
    void runSample(/* sample inputs */);
    void resetForSample(/* sample inputs */);

private:
    rng::SplitMix64 action_rng_;
    SimpleCardSampler card_sampler_;
    vector<TraversalFrame> frames_;
    size_t depth_ = 0;
    vector<UpdateRecord> updates_;
    vector<Hand> seat_hands_;
    array<uint8_t, 5> community_cards_{};
};
```

Each worker owns a complete deal sample. It prepares the seat hands and five-card board once, generates every alive player's card keys, and then runs one target traversal for every alive player before publishing its update data. The public worker interface therefore does not take a target-player index; that index remains an internal argument to `runTraversal()`.

This keeps the deal, sampler and derived card data inside one thread-local owner. It also changes the synchronization unit: with `T` workers and `P` alive players, one full cycle executes up to `T * P` target traversals against the same CFR snapshot. In heads-up training on 16 workers, that is 16 deal samples and 32 target traversals per reduction rather than 16 target traversals. The additional staleness is an explicit algorithmic trade-off for eliminating duplicate deal/key preparation and improving locality.

Retaining the pool across `run()` calls matters because checkpointing invokes `run()` repeatedly. Frame vectors, nested strategy/child capacities, sampler state and action RNG progression now survive those call boundaries. Changing the thread count may change worker-to-sample assignment and therefore the random sequence; deterministic behavior is expected only for a stable thread count and schedule.

#### Move RNG ownership into the persistent worker

Phase 0 fixes action-RNG replay by letting each short-lived run object borrow and advance its thread's RNG. Once workers become persistent, complete the ownership cleanup:

- store `rng::SplitMix64 action_rng_` by value in `ParallelHollowMCCFRWorker`;
- remove the external `thread_rngs` vector from `ParallelHollowMCCFR::run()`;
- derive one independent worker seed from the coordinator's `seed_maker_` during worker construction;
- retain and advance that RNG state across every `runSample()` call handled by the worker;
- update the RNG regression test to exercise consecutive samples on one persistent worker.

The coordinator remains responsible for creating worker seeds, while each worker becomes the sole owner and writer of its RNG stream. `SimpleCardSampler` owns the independent community-card RNG. Reproducibility is expected for the same master seed, worker count, and deterministic sample assignment. Reproducibility across different worker counts would require sample-index-derived random streams and is a separate design choice.

### 9.4 Eager per-deal card-key preparation

The cards key depends on the sampled player's hand and board, not on the action node or target traversal. Prepare all four betting-stage keys once for every alive player after sampling the full board:

```cpp
using StageKeys = array<CardsClusterKey, N_BETTING_STAGES>;
vector<optional<StageKeys>> cards_keys_by_player_;
```

`ICardsClusterKeyMap::getClusterCardsKeys()` performs one full-river key lookup. A river `CardsClusterKey` already contains the cluster chain `[preflop, flop, turn, river]`, so the method materializes the four stage keys by changing the observed prefix boundary. The canonical/intermediate-key path consequently runs once per alive hand and deal, rather than once per stage or target traversal.

Properties:

- exactly four small keys per alive player;
- no global synchronization;
- reset between samples;
- preserves arbitrary `ICardsClusterKeyMap` implementations;
- does not specialize around a fixed flop;
- shares keys across all target-player traversals owned by the worker;
- avoids repeated canonical and cluster lookup at action nodes.

This is explicitly a per-deal cache, not a global cache of every possible hand/board combination.

### 9.5 One board plus spans

Store one complete five-card board and pass stage-specific views:

```cpp
span<const uint8_t> boardForStage(Stage stage) const;
```

The span length is `nCardsOnStage(stage)`. Update hot card-key and equity APIs to accept spans, adding compatibility overloads where a broad immediate conversion is undesirable.

This removes allocation of duplicate board-prefix vectors.

The worker uses `SimpleCardSampler`, because joint hole hands are already selected by `JointHandRange` and only the missing community cards remain random. For every deal it:

1. resets the 52-card bit mask;
2. excludes each alive hand through `span<const uint8_t>`;
3. excludes the fixed board prefix;
4. copies that prefix into the worker's five-card array;
5. samples directly into the remaining mutable board subspan.

This removes `CardSampler::freezeCards()`, its 52-element dead-map rebuild, the temporary community-card vector and the subsequent vector-to-array copy from the traversal hot path. `SimpleCardSampler` retains generic bulk span methods rather than a hand-specific overload; `Hand::data()` and `Hand::size()` already provide a zero-copy view.

### 9.6 Avoid allocating normalized strategies

The worker must not allocate a normalized strategy for every lookup. The implemented design is:

- normalize directly into the frame's reusable strategy storage;
- perform normalization only during the frame's Initialize phase;
- retain the strategy until Finalize.

The non-allocating `strategy_utils::normalizeStrategy(input, output)` overload centralizes the formula. Phase 3 task 3.9 subsequently removed normalized caches from `RegretData`, leaving caller-owned frame storage as the only hot-path strategy buffer.

### 9.7 Phase 2 acceptance gate

- Player-node keys and strategies are constructed once per frame entry.
- Persistent frame/worker capacities stabilize after warmup.
- Per-sample card-key cache hits are instrumented and dominate misses at betting nodes.
- One deterministic small-tree traversal produces the same updates as the pre-refactor implementation.
- The implementation does not mutate shared strategy caches from worker threads.
- Allocator symbols no longer dominate the profile to the same degree.

Working performance target: another 15–30% reduction in training-only time relative to Phase 1, with actual targets reset from the new profile.

**Phase 2 result (2026-07-01, §4.6):**


| Criterion                                                   | Target                                  | Result                                                  | Status           |
| ----------------------------------------------------------- | --------------------------------------- | ------------------------------------------------------- | ---------------- |
| Training-only wall time                                     | −15% to −30% vs Phase 1                 | 25.037 s vs 38.242 s (−34.5%)                           | met              |
| Keys/strategies once per frame initialization               | yes                                     | initialization helpers only                              | met              |
| No shared `RegretData` strategy-cache mutation from workers | yes                                     | `getRegretSum()` + frame-local normalize                | met              |
| Persistent frame/worker reuse                               | yes                                     | `frames_` pool + per-thread `ParallelHollowMCCFRWorker` | met              |
| Per-sample cards-key cache effective                        | profile shows drop in canonical symbols | `getIntermKeysObservedStages` −3.4 pp flat              | met (by profile) |
| Cache hit/miss instrumentation                              | dominate misses at betting nodes        | not yet added                                           | open             |
| Deterministic regression vs pre-refactor                    | same updates within tolerance           | not yet run                                             | open             |
| Allocator share decrease                                    | no longer dominates to same degree      | 34.9% → ~26.8% flat                                     | met              |


Phase 2 is accepted on throughput and targeted hotspot removals. Remaining work: instrumentation (§18), deterministic regression (§17.3), then Phase 3 update records and Phase 4 compact keys.

### 9.8 Phase 2.5 refinement overview

Phase 2.5 completes the conceptual shift from a short-lived target-player traversal object to a persistent deal worker:

- each worker samples one complete community board and prepares every alive player's four stage keys once;
- the same worker then runs every target-player traversal for that deal, sharing the immutable deal-derived data without cross-thread communication;
- action and deal RNG state remain fully worker-local and persist across `run()` calls;
- traversal frames are retained as a reusable implicit DFS stack with explicit Initialize / TraverseChildren / Finalize phases;
- frame keys, strategies, and child-value buffers are reset logically while retaining their allocated capacity;
- transient frame results are propagated directly rather than retained as redundant frame fields;
- obsolete coordinator state (`player_ranges_`, `alive_players_`, and the full post-construction `JointHandRange`) is not retained.

The synchronization unit is now a deal rather than a target traversal. With 16 heads-up workers, a full cycle performs 16 deals and 32 target traversals before reduction. This deliberately doubles the number of target traversals using the same CFR snapshot, but removes duplicate deal sampling and card-key preparation. The measured Phase 2.5 result is recorded in §4.7.

## 10. Phase 3: append-only per-deal update records



### 10.1 Worker-owned reusable record pool

Phase 2.5 changed the worker unit from one target traversal to one complete deal. The existing `update_data_` map is reset once before the worker runs every target-player traversal for that deal. Its replacement must therefore be described and owned as **per-deal** storage:

```cpp
struct UpdateRecord {
    ActionId action_id;
    CardsClusterKey cards_key;
    StrategyDelta update;
};

vector<UpdateRecord> update_records_;
size_t n_update_records_ = 0;
```

Append one record whenever an active-player frame is finalized. The worker exposes only the active prefix, for example `span<const UpdateRecord>(update_records_.data(), n_update_records_)`.

Do not assume that `vector::clear()` solves allocation churn. It retains the outer vector allocation but destroys every record's heap-backed key and delta vectors. Prefer a logical-size record pool:

- reuse `update_records_[n_update_records_]` when the slot already exists;
- move the completed frame's `CardsClusterKey` into the slot while retaining the
  dense `ActionId`;
- resize/fill the two delta arrays without releasing their capacity;
- increment the logical count;
- reset only `n_update_records_` at the start of the next deal.

Start with the simplest correct append-only representation if necessary, then measure the retained-slot version separately. The essential Phase 3 property is removal of the per-deal hash table; nested allocation reuse is a second, explicit step rather than an assumed consequence of using a vector.

Benefits:

- contiguous iteration during reduction;
- no per-deal hash-table allocation, probing, hashing, or equality;
- no `shared_ptr<UpdateData>` allocation or ownership transfer;
- the frame's card key can be moved into the record after the CFR lookup;
- records can later be partitioned efficiently for parallel reduction.



### 10.2 Deal-wide uniqueness proof requirement

The uniqueness scope is the complete `runSample()`, not an individual target traversal. One Phase 2.5 worker runs all alive target players into the same update container, so two records emitted by different target traversals would previously have been merged by the per-deal map.

Before replacing that map, use its existing insertion result as the cheapest direct check:

```cpp
auto [update_it, inserted] = update_data_->try_emplace(key, n_actions);
assert(inserted);
```

The assertion begins after `resetWorker()` and remains active across every target-player traversal in that deal. A duplicate between deals is expected and must not trigger this assertion.

Expected reasoning:

- the hollow structure is a tree rather than a DAG;
- action history is part of the complete key;
- each active-player frame emits exactly once during Finalize;
- opponent nodes select one branch;
- revisiting a frame after a child does not emit an intermediate update;
- target-player traversals update disjoint acting-player nodes, or the complete key otherwise distinguishes those nodes.

Verification:

- assert the current map's `inserted` result on the reference workload, including both target players;
- count duplicate attempts in a benchmark/debug build before making them fatal;
- inspect tree-building code for shared child nodes/transpositions;
- verify that `StrategyKey` distinguishes any player nodes that could otherwise share card clusters and action history;
- compare one deterministic deal, including every target traversal, between map and record implementations.

If the assertion fails, the vector design needs a per-deal grouping step or a key correction; a per-traversal proof is insufficient.



### 10.3 Non-owning coordinator handoff

Persistent workers should retain their record pools. Remove the current chain of one heap-allocated map, one `shared_ptr`, and one `updates_this_cycle` owner entry per deal.

After the OpenMP traversal region:

- obtain a non-owning `span<const UpdateRecord>` from each participating worker;
- reduce it before that worker begins another `runSample()`;
- keep enough cycle-index/worker-index information to handle a partial final cycle;
- do not let a span outlive the worker or the next logical reset of its record buffer.

With the current `samples_per_worker_per_sync = 1`, each participating worker owns exactly one deal's records. A later Phase 6 change that runs several deals per worker must add explicit deal-boundary offsets; it must not silently turn several deals into one aggregation/clamping unit.



### 10.4 Preserve aggregation and CFR+ ordering

The current per-deal map sums duplicate deltas before calling `accumulateRegretDelta()`, which applies CFR+ non-negative clamping. Applying duplicate vector records independently can therefore produce a different result.

Required semantics:

- if deal-wide uniqueness is proven, apply each record once;
- if duplicates exist, group/sum equal records within that deal before applying them;
- never treat independent records as equivalent to the old aggregation without proving uniqueness;
- reduce deals in `cycle_preflop_idx` order, matching the current serial outer reduction;
- cross-deal same-key order was originally pinned here because clamping makes reordering observable; since 2026-07-26 that requirement is dropped (§14.4) — reordering is accepted as stochastic variation, validated by exploitability (§19).

Record order inside a deal is irrelevant only after proving all emitted keys are distinct. Phase 7 sharding may parallelize freely across keys and deals; only the per-deal aggregation boundaries remain binding (§14.4).



### 10.5 Moving records into global storage

An append-only record permits moving a completed frame's `CardsClusterKey` into
the record. After Phase 5, the global storage key is split: the `ActionId`
selects an action bucket and the `CardsClusterKey` indexes that bucket. Keys
inside the old per-deal hash map were const and generally could not be moved out
without node extraction.

If `BucketedCFRData::tryEmplaceRegret()` later gains an rvalue overload for
new-card-key insertion, use it only after confirming the actual GTL map
implementation does not consume the key when insertion fails. The
failed-insertion path still needs the record key long enough to finish reduction
and reset/reuse the slot safely.



### 10.6 Instrumentation and isolated benchmark

Add low-overhead benchmark/debug counters for:

- records emitted per target traversal and per deal;
- duplicate insertion attempts across the complete deal;
- record-pool capacity and growth events;
- nested regret/strategy-delta vector growth events;
- global regret-map hits and inserts;
- traversal time versus serial reduction time;
- record reduction count and bytes/capacity retained per worker.

Benchmark the record-storage change before combining it with `EquityCalc` or `LivePlayersIdx` work. Use the Phase 2.5 equal-work baseline from §4.7: five clean 2.5M-deal runs, with **18.643 s median** for 5M target traversals. Capture a flat and call-graph profile and specifically compare:

- direct allocator share (~25.8% in Phase 2.5);
- per-deal update-map `prepare_insert` (~1.7% flat);
- key/vector allocation call chains beneath active-frame finalization;
- serial reduction share and time.

The 5M-deal / 10M-target profile is a scaling check, not the primary equal-work acceptance baseline.



### 10.7 `EquityCalc` span cleanup background

This cleanup is now owned by Phase 5.5 (§12.7). The first span migration is already visible in the hot interfaces: `EquityCalc`,
`FirstPlayerEquityCache`, `IEquityMap`, and terminal-node EV methods accept
`span<const uint8_t>` board inputs. The remaining work is therefore not a broad
signature rewrite; it is an audit of the allocation seams that still build
temporary vectors around those span-shaped APIs.

Keep the boundary explicit:

- hot training traversal must prefer scalar heads-up equity and avoid temporary
  `vector<Hand>` / `vector<double>` / board copies;
- precompute/startup code may allocate, but should use fixed board-prefix
  storage where it already immediately converts vectors into arrays;
- executable/debug tools may keep convenience vectors unless they share hot
  library helpers.

#### 10.7.1 Add a direct heads-up scalar equity interface

`IEquityMap::getEquityFirstPlayer(first_player, span<Hand> opponents, board)`
is general-ish, but the hot postflop solver is heads-up and only needs one
opponent. Add a direct two-hand overload:

```cpp
virtual double getEquityFirstPlayer(
    const Hand& first_player,
    const Hand& second_player,
    span<const uint8_t> community_cards
) const = 0;
```

Then keep the existing opponent-span overload as a small compatibility wrapper
that validates `opponents.size() == 1` and forwards to the scalar overload.
Implement the scalar override in `FirstPlayerEquityCache` by forwarding to its
existing `getFirstPlayerEquity(hand0, hand1, board)` path.

#### 10.7.2 Use scalar heads-up EV in terminal nodes

`HollowTerminalNodePotEquity::getPlayerEV(...)` still builds a temporary
`vector<Hand>` for every contested pot and asks the equity map for a
`vector<double>`, even when the pot is heads-up and only one player's EV is
needed.

Add a two-player fast path:

1. confirm the target player is one of the two pot players;
2. identify the opponent seat;
3. validate both seat hands are present;
4. call the scalar `getEquityFirstPlayer(target_hand, opponent_hand, board)`;
5. add `equity * pot.amount` directly.

Retain the existing generic `getEquity(span<Hand>, board)` fallback for
multiway pots. Do not remove the vector-returning API in this slice; make the
heads-up hot path stop using it.

#### 10.7.3 Add scalar fallback helpers inside `EquityCalc`

The precomputed tables normally handle preflop/flop/turn HU lookup. When a table
is missing, the scalar methods currently fall back through vector-returning
generic paths such as:

```cpp
const Hand hu_hands[2] = {hand_1, hand_2};
return getEquityTurn(hu_hands, community_cards)[0];
```

Add private scalar fallback helpers instead:

- preflop/flop fallback through the ompeval enumeration path, returning only
  player 0's result;
- turn fallback that enumerates river cards and accumulates a scalar HU result;
- river already has a scalar direct evaluator and should remain the canonical
  no-allocation river path.

This mostly protects future benchmark configurations where a precompute table is
disabled or unavailable.

#### 10.7.4 Add an output-span generic equity helper

Introduce an optional internal form:

```cpp
void getEquityInto(
    span<const Hand> hands,
    span<const uint8_t> community_cards,
    span<double> output
) const;
```

Then keep the public vector-returning method as a convenience wrapper:

```cpp
vector<double> getEquity(...) const {
    vector<double> out(hands.size());
    getEquityInto(hands, community_cards, out);
    return out;
}
```

This lets future multiway callers reuse caller-owned storage without forcing a
large call-site migration in the same patch.

#### 10.7.5 Remove small internal vector churn

Clean the obvious fixed-size/vector churn in `EquityCalc` implementation:

- reserve or pre-size `ompeval::CardRange` storage in `getEquityPreTurn`;
- move `vector<uint16_t> ranks` allocation out of the inner river-card loop in
  `getEquityTurn`, or specialize the HU fallback and leave generic multiway
  code simple;
- pre-size `ranks` in `getEquityRiver`;
- avoid vector construction when an array/span view is enough.

This is hygiene unless profiling shows the non-precomputed fallback path is
active in the benchmark.

#### 10.7.6 Replace packed-vector lookup in `EquityPrecompute`

`EquityPrecompute::getFirstPlayerEquity()` has a maximum packed key length of
eight cards for the preflop/flop/turn tables. Replace temporary
`vector<uint8_t> packed` with fixed storage such as:

```cpp
array<uint8_t, 8> packed{};
size_t pack_n = 4 + community_cards.size();
```

Call `CanonicalFormCards::getCardsFormId(packed.data(), pack_n)` directly. Keep
the broader canonicalization call unchanged in the first patch if it still
requires vector inputs; adding span overloads to `CanonicalFormCards` is a
separate game-model cleanup because it has wider call-site impact.

#### 10.7.7 Convert equity-cache precompute board plumbing

`FirstPlayerEquityCache::precomputeStageBoards()` already stores each work item
as:

```cpp
array<uint8_t, 5> board{};
uint8_t n_board = 0;
```

Move that representation one step earlier. Replace `vector<vector<uint8_t>>`
board plumbing with a small local board-prefix type:

```cpp
struct BoardPrefix {
    array<uint8_t, 5> cards{};
    uint8_t n_cards = 0;
};
```

Then generate precompute boards directly as `BoardPrefix` objects and pass
`span<const BoardPrefix>` or `const vector<BoardPrefix>&` into
`precomputeStageBoards()`. This removes the adapter overload
`computeEquityEntry(..., const vector<uint8_t>&)` and avoids creating board
vectors only to copy them into arrays.

#### 10.7.8 Audit and acceptance

After implementation, search for remaining equity-shaped temporary containers
and classify them:

- traversal hot path: remove or justify;
- precompute/startup: acceptable if fixed-buffer conversion would not simplify
  the code;
- executable/debug tooling: leave alone unless it calls shared hot helpers.

Acceptance for this slice:

- Release build passes;
- one focused equity equivalence test compares the scalar heads-up path against
  the existing vector-returning path for preflop/flop/turn/river boards;
- snapshot and existing equity-cache correctness tests still pass where present;
- profile/benchmark records `ParallelHollowMCCFR::run()` separately;
- compare `HollowTerminalNodePotEquity::getPlayerEV`,
  `FirstPlayerEquityCache::getFirstPlayerEquity`,
  `EquityPrecompute::getFirstPlayerEquity`, allocator symbols, and total
  run-only time before accepting the cleanup.

Expected impact is modest but useful. The cleanup should remove allocation noise
and make later slab/batching work cleaner; it should not be expected to produce
another Phase-2-sized jump by itself.

### 10.8 Optimize and integrate `LivePlayersIdx`

Make `LivePlayersIdx` suitable for traversal hot paths before using it to compact worker storage:

- replace the `unordered_map<int, int>` player-to-alive mapping with a dense vector or fixed small array indexed by seat, using an invalid sentinel for dead players;
- validate dead-player indices and duplicates during construction;
- make one immutable `LivePlayersIdx` the source of truth for player count, alive-player order, and seat/alive-index conversion;
- pass or reference that topology from `ParallelHollowMCCFR` into persistent workers instead of repeatedly passing `alive_player_idxs` and `n_players` to `runSample()`;
- remove the redundant `alive_players_` field and avoid duplicating topology already represented by `preflop_hands_.player_idxs` or `CubeIndexing`;
- remove the outer `optional` from per-player card-key storage immediately if seat-indexed storage remains sufficient;
- only switch hot worker arrays to compact alive-player indexing when the direct `aIdx()` lookup is cheap and the additional translation is justified.

The main objective is a consistent, immutable player-topology interface. Saving a handful of dead-seat entries is secondary and must not introduce hash lookups at every action node.

### 10.9 Trim `RegretData` to authoritative state

`RegretData` now stores only:

```cpp
vector<double> regret_sum_;
vector<double> cumulative_strategy_not_norm_;
```

The instant-regret vector, both normalized-strategy caches, cache-validity flags, and stateful instant-regret update API were removed. Current strategy normalization writes into caller-owned worker/frame storage through the shared non-allocating `strategy_utils::normalizeStrategy()` overload. Final cumulative strategy is normalized on demand for serialization or evaluation.

The compiled older CFR engines were migrated to explicit `accumulateRegretDelta()` and `accumulateStrategyDelta()` calls rather than retaining compatibility state inside every infoset. Binary snapshot compatibility is unchanged because snapshots already contained only regret sums and unnormalized cumulative-strategy sums.

### 10.10 Phase 3 acceptance gate

For the update-record slice:

- the current-map insertion assertion reports zero duplicate keys across a complete deal, or a documented grouping fallback preserves the old aggregation;
- (dropped 2026-07-26, §19) the complete-deal map-versus-record differential comparison; uniqueness is accepted via seeded debug-build assertion runs instead;
- deal reduction remains in sample order and CFR+ clamping boundaries are unchanged;
- workers expose non-owning record spans and no longer allocate/return `shared_ptr<UpdateData>` maps;
- record-pool capacity stabilizes after warmup, with nested growth counters reported rather than assumed;
- per-deal update-map `prepare_insert` disappears and allocator/hash costs decrease measurably;
- five clean equal-work runs do not regress the 18.643-second Phase 2.5 median by more than the §19 threshold.

`EquityCalc` / canonical span cleanup is now tracked as Phase 5.5 (§12.7).
`LivePlayersIdx` cleanup remains a separate open slice (§10.8). Their completion
is not required to accept or attribute the update-record result.



## 11. Phase 4: fixed-storage `CardsClusterKey`

> **Status note:** The fixed `CardsClusterKey` representation described in §11.1 was already implemented by at least Phase 3 (`solver/include/solver/straregy_key/cards_cluster_key.h`). This phase therefore focused on eliminating remaining heap-backed canonical intermediates (§11.5) and preserving snapshot compatibility (§11.4).



### 11.1 Representation

Replace `vector<uint32_t>` with fixed storage and a count:

```cpp
class CardsClusterKey {
public:
    static constexpr size_t max_observed_stages = 4;

private:
    array<uint32_t, max_observed_stages> clusters_{};
    uint8_t n_observed_stages_ = 0;
};
```

The four observed cluster stages are preflop, flop, turn, and river. Do not use a generic `N_STAGES` value if it includes showdown.

Expose the active prefix as:

```cpp
span<const uint32_t> getClustersOnObservedStages() const;
```



### 11.2 Construction

Canonical/cluster key creation should fill the array directly and increment the count. It should not construct an intermediate cluster vector.

### 11.3 Equality and hashing

- Compare counts first.
- Compare only the active prefix.
- Hash the count and active prefix.
- Benchmark whether caching the card-key hash remains useful; hashing at most four inline integers may be cheaper than enlarging every stored key with a cached `size_t`.



### 11.4 Serialization compatibility

Continue writing the same logical vector payload:

- write active count/length in the existing vector format;
- write only active IDs;
- deserialize into the fixed array;
- validate lengths `1..4`.

Old snapshots must round-trip through the new representation.

### 11.5 Canonical intermediate storage

Replace hot temporary vectors with fixed arrays and counts:

- observed intermediate keys: at most three postflop entries, or four including preflop;
- canonical IDs: same bounded count;
- clusters: four entries;
- `cc_b52_coef`: `array<uint64_t, 5>`.

Replace repeated `pow52()` calls with a small compile-time table or incremental multiplication only after correctness tests cover identical key generation.

### 11.6 Phase 4 acceptance gate

- One old snapshot loads and round-trips successfully.
- A focused card-key test covers observed-stage lengths one through four.
- `CardsClusterKey` construction performs no heap allocation.
- `CardsClusterKey::operator==`, `memcmp`, and card-key allocation shares fall substantially.
- Memory per global infoset decreases.



## 12. Phase 5: dense action IDs and action buckets

This is the long-term solution to repeated action-key storage, hashing, and copying.

### 12.1 Distinguish action buckets from reduction shards

- An action bucket is one card-key map for one unique `ActionHistoryKey`.
- A reduction shard is a group of buckets assigned to one reducer thread.

They may align initially, but they are different concepts.

### 12.2 Precompute dense action IDs

Before training, traverse all action nodes and intern their action keys:

```cpp
using ActionId = uint32_t;

flat_hash_map<ActionHistoryKey, ActionId> action_ids;
vector<ActionHistoryKey> action_keys;
```

Interning uses normal hash/equality once during initialization. Equal action keys receive the same dense ID. Hash collisions are resolved by equality and cannot create duplicate IDs.

Do not assign a distinct ID blindly to every node: if two nodes have equal action keys, current `StrategyKey` semantics treat them as the same action component and the bucketed design must preserve that behavior.

### 12.3 Bucketed CFR layout

```cpp
using CardsRegretMap =
    gtl::flat_hash_map<CardsClusterKey, RegretData>;

struct ActionBucket {
    CardsRegretMap regret_by_cards;
};

vector<ActionBucket> action_buckets;
```

Each action node stores or is associated with its `ActionId`. The hot lookup becomes:

```cpp
ActionBucket& bucket =
    cfr_data.action_buckets[action_node->getActionId()];
auto regret_it = bucket.regret_by_cards.find(cards_key);
```

The tree should store only the dense ID, not a pointer to one particular solver's mutable regret map. This permits one tree to be used with multiple CFR datasets.

### 12.4 Benefits

- action history stored once per unique action key rather than once per cards infoset;
- no action-history hash in the hot lookup;
- no action-history equality check in the bottom-level map;
- no action-history copy in every global key;
- smaller bottom-level map keys;
- natural units for reduction ownership and instrumentation.



### 12.5 Loading and serialization

The current snapshot format can remain combined-key based.

Serialization:

- iterate action buckets;
- recover `ActionHistoryKey` from `action_keys[action_id]`;
- combine it with each cards key only for output;
- write the existing `StrategyKey` payload.

Loading options:

1. Build/load the tree and action registry before loading regret data.
2. Load regret keys first, intern their action histories into a shared registry, then let tree nodes intern against the same registry.
3. Introduce a versioned snapshot registry table and stable serialized action IDs.

Option 1 is simplest if initialization order can be changed. Option 2 preserves current order but requires careful shared registry ownership. Option 3 offers the best load/save performance but is a file-format project and should be deferred.

### 12.6 Phase 5 acceptance gate

- A focused registry test confirms equal action keys resolve to the same ID and IDs remain fixed for one registry lifetime.
- One representative snapshot round-trip preserves its logical strategy/regret data.
- One small deterministic run matches the combined-key implementation.
- Action-key hash/copy work disappears from the training profile.
- Global CFR memory usage decreases materially.



### 12.7 Phase 5.5: equity and canonical span/fixed-buffer cleanup

Phase 5.5 is a cleanup phase between action buckets and the heavier memory-layout
work. Implementation landed 2026-07-21, with follow-up cleanup through
2026-07-23: hot equity APIs use direct HU scalar paths and span/fixed-buffer
helpers; the MCCFR worker owns cards, stage selection, backend access and lazy
equity materialization; terminal EV consumes an immutable stage-free lookup.
`CanonicalFormCardsT` returns `HandAndCommunityCards`, routes production
canonicalization through unrolled stage-independent/dependent fast paths, and
keeps `cardsToCanonicalFormViaBlockLoop` as the generic block-loop reference for
consistency checks.

Remaining vector seams are intentionally deferred where they are precompute-only
(`vector<vector<uint8_t>>` combo enumeration in canon/equity cache precompute,
`PlayerRoundCards` stage-rebuild staging) or multiway/tooling paths. The
equal-work performance gate and focused correctness closure in §12.7.7 are
accepted. Use `hollow-postflop-20260723-041158` as the Phase 6 baseline.
Packed-key snapshot migration/versioning remains tracked under partial Phase 8.

The accepted measurement is a current-tree combined result, not isolated
attribution to the original span cleanup. It also contains
`CardsClusterKeyDirectCache`, the packed `CardsClusterKeyBytes` representation,
and the worker-owned lazy equity lookup. Use it as the Phase 6 baseline, while
tracking the packed-key snapshot contract separately under Phase 8.

This phase owns the detailed `EquityCalc` plan in §10.7 and extends it to
`CanonicalFormCardsT`.

#### 12.7.1 Direct heads-up scalar equity map API

Add a true heads-up scalar `IEquityMap` method:

```cpp
virtual double getEquityFirstPlayer(
    const Hand& first_player,
    const Hand& second_player,
    span<const uint8_t> community_cards
) const = 0;
```

Keep the existing opponent-span overload as a compatibility wrapper. Implement
the direct override in `FirstPlayerEquityCache` by forwarding to the existing
two-hand lookup path.

#### 12.7.2 Stage-free terminal equity and worker-owned lazy HU values

`IPlayerEquityLookup::getEquity()` does not take a stage. For each deal, the
worker owns the two seat hands and full board, clears four
`optional<HeadsUpPlayerEquityLookup>` slots during reset, and materializes one
scalar HU value only when a stage is first reached. Both target-player
traversals reuse that value. `SHOWDOWN` aliases the river slot.

`HeadsUpPlayerEquityLookup` stores only two seat IDs and the first player's
equity; it returns that value or its complement after validating the requested
pot pair. Terminal EV therefore has no card, stage, bitmap or equity-backend
responsibility. Keep `DirectPlayerEquityLookup` as the fixed-stage general
fallback outside the specialized worker path.

#### 12.7.3 `EquityCalc` scalar fallbacks and output-span helper

Remove scalar fallback paths that call vector-returning generic methods just to
read `[0]`. Add direct preflop/flop/turn heads-up fallback helpers for
configurations where a precompute table is missing. River already has a direct
scalar evaluator.

Optionally add:

```cpp
void getEquityInto(
    span<const Hand> hands,
    span<const uint8_t> community_cards,
    span<double> output
) const;
```

Then keep `vector<double> getEquity(...)` as a convenience wrapper. This
lets future multiway callers reuse storage without forcing the whole codebase to
migrate in one patch.

#### 12.7.4 Fixed-buffer `EquityPrecompute` lookup packing

`EquityPrecompute::getFirstPlayerEquity()` packs at most eight cards for
preflop/flop/turn tables. Replace temporary `vector<uint8_t> packed` with fixed
storage and pass `packed.data(), pack_n` to
`CanonicalFormCards::getCardsFormId`.

Do not force the broader canonicalization rewrite in the same patch if
`CanonicalFormCardsT::handsAndBoardToCanonical()` still requires vector inputs;
that is handled in §12.7.6.

#### 12.7.5 Fixed board-prefix precompute in `FirstPlayerEquityCache`

Move the existing `array<uint8_t,5> + n_board` representation one step earlier
in equity-cache precompute. Replace `vector<vector<uint8_t>>` board plumbing
with a small fixed board-prefix type and pass spans or references to those
prefixes into `precomputeStageBoards()`.

This removes the adapter overload
`computeEquityEntry(..., const vector<uint8_t>&)` and avoids board vectors that
exist only to be copied into arrays.

A fixed five-card board returns before allocating or computing cache entries;
river equity is calculated directly. The return also precedes
`4 - n_fixed_cc`, so the remaining unsigned combination bound is valid for all
cacheable board lengths.

#### 12.7.6 `CanonicalFormCardsT` span and fixed-buffer overloads

`CanonicalFormCardsT` still exposes vector-oriented helpers in several places.
Add span/fixed-buffer overloads where doing so is local and keeps ownership
obvious:

- span input overloads for canonicalization entry points that only observe card
  sequences;
- fixed-output or caller-owned-output helpers for common short card layouts
  where maximum size is known;
- `Hand` / board span overloads for `handsAndBoardToCanonical()` so equity
  lookup can stop materializing a `vector<uint8_t>` board just to canonicalize;
- keep vector-returning wrappers for tests, tools, pybind, and compatibility.

Do not rewrite the entire canonical subsystem in one pass. Prioritize the paths
called from `EquityPrecompute`, `SinglePlayerCanonCache`, and the current
training/equity profile. The acceptance criterion is reduced temporary-vector
construction without changing canonical IDs.

#### 12.7.7 Audit, tests, and current-tree benchmark

After implementation, search for remaining temporary `vector<uint8_t>`,
`vector<Hand>`, and `vector<double>` construction around:

- `EquityCalc`;
- `FirstPlayerEquityCache`;
- `EquityPrecompute`;
- `CanonicalFormCardsT`;
- terminal-node EV.

Classify remaining uses as hot traversal, precompute/startup, or tooling. Do not
chase tooling-only vectors unless they call shared hot helpers.

Acceptance:

- [x] focused equity equivalence test comparing scalar HU and vector-returning paths
  for preflop/flop/turn/river (`test_equity_calc_span.cpp`);
- [x] focused canonical equivalence test comparing fast paths against generic
  block-loop canonicalization on representative board sizes and both
  canonicalization modes (`canonical_form_fast_path_test.cpp`,
  `canonical_benchmark_state_indep_solver_exec`);
- [x] an empty `CardsClusterKeyBytes` / `CardsClusterKeyArray` rejects `stage()`
  instead of underflowing `size() - 1`;
- [x] directly cover the worker's lazy-stage lifecycle: no calculation during
  reset, one calculation on first access, reuse on repeated access and the
  second target traversal, invalidation on the next deal, and
  `SHOWDOWN`/`RIVER` slot sharing;
- [~] current-format packed-key round-trip coverage exists; compatibility with
  the older count-plus-cluster-vector snapshot payload is tracked by Phase 8
  because the packed representation landed ahead of the slab work;
- [x] one profile and three clean equal-work runs against the latest Phase 4+5
  baseline;
- [x] compare `HollowTerminalNodePotEquity::getPlayerEV`,
  `EquityPrecompute::getFirstPlayerEquity`, `SinglePlayerCanonCache`, allocator
  symbols, and total `ParallelHollowMCCFR::run()` time. Profile
  `hollow-postflop-20260723-041158` has clean run-only times of 6.096, 6.138 and
  6.397 s: 6.138 s median / approximately 815k target traversals per second.
  This is 18.0% faster than Phase 4+5 repeat C (7.481 s), and user cycles fell
  from 137.985B in the preceding lazy implementation to 135.908B. The
  performance gate is accepted for the current combined state; see §22.

The controlled 2026-07-27 re-run in §4.9 confirmed that this is an `NDEBUG`
performance baseline: 6.130 s median with `NDEBUG`, versus 8.156 s when the
per-deal collision-test path is compiled in.

Expected impact is modest but valuable. This phase should remove allocation
noise and make Phase 8 slab work cleaner; it is not expected to deliver another
Phase-2-sized jump.

## 13. Phase 6: persistent OpenMP region and configurable batching

### 13.0 Baseline, prerequisites, and sequencing

The Phase 6 equal-work reference is the 2026-07-23 combined state
(`hollow-postflop-20260723-041158`): **6.138 s median / ~815k targets/s** for 5M
target traversals, built with `NDEBUG` (§4.9, §19, §22). The 2026-07-27
configuration-control repeat measured 6.130 s and confirms that reference. Do
not compare against the 18.643 s Phase 2.5 median; it predates the Phase
3–5.5 work. Do not compare a non-`NDEBUG` collision-test run directly against
6.138 s; its separate diagnostic reference is 8.156 s.

Before restructuring, add the minimum instrumentation this phase and Phase 7
depend on (§18): a reduction-time versus traversal-time split, batch and
partial-batch counters, and per-worker update-storage growth. Context switches
come from `perf stat`; the passive baseline recorded ~9.38M (§4.1).

Sequencing decision (2026-07-26): Phases 6 and 7 execute **before** Phase 8
slabs, as mechanism validation against the existing map-backed action buckets.
Validating the concurrency changes against battle-tested storage isolates
parallel-merge bugs from layout bugs. The accepted cost is measurement
validity, not feasibility: reduction cost, optimal shard counts, and optimal
batch sizes all shift when Phase 8 replaces the storage layout, so tuning
decisions made in Phases 6–7 are provisional and are re-examined after Phase 8
(§13.2, §14.0).

### 13.1 Persistent parallel region

Replace repeated `parallel for` construction with one persistent `omp parallel` region containing explicit traversal and reduction phases.

Initial version should preserve the current synchronous batch size of one sample per worker:

```text
parallel traversal phase
barrier
master reduction phase (serial path) or barrier + omp-for shards + master tail
(implicit barrier)
repeat
```

Persistent worker storage already exists — Phase 2.5 stores the worker pool on
`ParallelHollowMCCFR` and retains frames, RNG, and sampler state across `run()`
calls — so the remaining win here is narrower than originally written: removing
repeated team creation/teardown and the associated worker wake/sleep churn, and
providing the phase structure that batching (§13.2) and sharded reduction (§14)
require.

Each cycle inside the persistent region must use **exactly two thread-team
synchronizations**, not one per instrumentation probe:

```text
traverse (all threads; per-worker beginSynchronizationBatch + deals)
#pragma omp barrier
#pragma omp master { measure + reduce + advance remaining/counters + phase stats }
(implicit barrier on master exit)
repeat
```

Do **not** wrap timers or counter updates in separate `#pragma omp single` blocks
— each carries an implicit barrier and, with 16 threads and ~156k cycles at
batch size 1, dominated the 2026-07-26 profile (~19.5M context switches vs the
~9.4M passive baseline). Serial reduction runs under `#pragma omp master` so
thread 0 keeps the CFR working-set locality that the old out-of-region reducer
had.

Barriers remain.

The region lives inside one `run()` call. Checkpointing invokes `run()`
repeatedly, so frequent `--save-every` operation still pays one team
construction per call; keep checkpoint cadence coarse while benchmarking this
phase.

### 13.2 Configurable samples per synchronization

Expose a parameter such as:

```cpp
size_t samples_per_worker_per_sync = 1;
```

Benchmark at least `1`, `2`, `4`, `8`, `16`, and `32` where runtime permits.

Increasing it reduces:

- barrier count;
- worker sleep/wake cycles;
- reduction frequency;
- temporary storage turnover.

But it also means more traversals read the same stale CFR snapshot. This changes the update schedule and must be evaluated as an algorithmic parameter, not treated as a purely mechanical optimization.

After the Phase 2 deal-owned worker refinement, `samples_per_worker_per_sync = 1` already means `n_alive_players` target traversals per worker. Any batch-size experiment must therefore report both deal samples and actual target traversals per synchronization.

#### 13.2.1 Two worker reset scopes

Batching is only correct once the worker distinguishes **per-deal** reset state
from **per-synchronization** reset state. **Implemented 2026-07-26:**
`resetWorkerForDeal()` holds the per-deal scope; `beginSynchronizationBatch()`
holds the per-sync record-pool scope. The old `resetWorker()` name is retired.

- **Per deal** (`resetWorkerForDeal()`): hands, board sampling, per-stage
  equity lookups, the `(alive rank, stage)` cards-key catalog, and the debug
  per-deal uniqueness set `deal_keys_debug_`. The uniqueness assertion is a
  per-deal invariant (§10.2): the same `(action_id, cards_key)` legitimately
  recurs across different deals inside one batch, so clearing this set per
  synchronization instead would fire spurious assertions in debug builds.
- **Per synchronization** (`beginSynchronizationBatch()`):
  `n_update_records_`, `deal_record_ends_`, and `shard_record_indices_`. The
  record pool vector keeps its capacity and grows append-only across every deal
  of the batch; the worker publishes one span covering the whole batch at the
  barrier.

Resetting the pool per deal while batching loses and corrupts updates rather
than merely reordering them. `getNextUpdateRecordEntry()` reuses slots from
index 0, and `getUpdateRecords()` returns a non-owning span into
`update_records_`, so a worker that ran deal A then deal B and published a span
after each would: overwrite A's records with B's, so A's deltas are never
applied; hand the coordinator two spans that both start at offset 0, so B's
deltas are applied twice; and, if B emitted fewer records than A, leave the
first span reading a stale tail of A's records. If the pool or a nested
`StrategyDelta` vector reallocates during B, the earlier span dangles outright.

Per-deal aggregation boundaries (§10.4) are preserved automatically by this
layout: records stay in deal order within the worker and are still applied one
at a time with CFR+ clamping between them, so no merge step is introduced.
Keeping records in deal order within each worker also leaves the Phase 7 shard
partition (§14.3) free to reproduce the serial reduction order exactly.

Required evaluation:

- throughput per actual traversal;
- memory growth in per-worker update storage;
- context switches and migrations.

Run a broader convergence comparison only before changing the default to a batch size greater than one. Exploratory performance measurements do not each require a full convergence campaign.

Defer any default change — and the convergence campaign that justifies it —
until after Phase 8: slabs shrink per-record reduction cost and therefore move
the optimal batch size (§13.0). Sweep exploratorily now; lock in defaults after
the re-tune.

### 13.3 Thread affinity

Continue benchmarking:

```bash
OMP_WAIT_POLICY=PASSIVE
OMP_PLACES=cores
OMP_PROC_BIND=close
```

Test physical-core counts and selected lower counts. Persistent workers make affinity more valuable because their frame caches, update buffers, samplers, and RNG state become thread-local working sets.

### 13.4 Phase 6 acceptance gate

- Batch-size-one training quality is validated per §19 (component tests plus exploitability; bitwise differential comparison dropped 2026-07-26).
- Batch-size-one training time is assessed against the 6.138 s `NDEBUG`
  reference using repeated-run spread and the mechanism evidence required by
  §19; there is no universal percentage rejection threshold.
- Context switches do not regress materially vs the passive baseline (~9.4M at 2.5M deals / 16 threads, §4.1). The first persistent-region implementation (2026-07-26) regressed to ~19.5M by inserting extra `omp single` barriers around timers; the corrected two-barrier layout targets parity with the old fork/join count (~2 team syncs per cycle), not an order-of-magnitude drop until batching (§13.2) cuts cycle count.
- No active-spin regression.
- In diagnostic builds, master-observed parallel and reduction phase timing sums
  to `run()` wall time within measurement noise. In production-performance
  builds, `NTIMING` compiles all per-cycle clock reads and timing-only master
  regions out; the phase fields are then intentionally zero while the outer
  `run_wall_s` timer remains active.
- Configurable larger batches are documented as algorithmic variants.
- Default batch size changes only after a targeted multi-seed quality comparison is accepted; that comparison is deferred until after the Phase 8 re-tune (§13.0, §13.2).
- Per-ActionId record counter removed (formerly `--track-records-per-action-id`).

Closure evidence (2026-07-29): the final `NDEBUG`/`NTIMING` screen reduced
context switches to approximately **296k** at batch 16 / 16 shards, and the
focused `ParallelHollowMCCFR*` suite passed 17 tests from 6 suites. Phase 6
implementation/performance work is closed; the deferred quality comparison
still gates any default change.



## 14. Phase 7: sharded synchronous reduction

### 14.0 Measurement gate, scope, and map-backed caveats

Phase 7 runs before Phase 8 by the sequencing decision in §13.0: it validates
the sharded-merge mechanism (partitioning, barrier discipline, one-writer
ownership) against the current map-backed action buckets. Its
performance numbers are provisional until slabs land.

Gate: before implementing, use the §13.0 reduction/traversal timing split to
measure what share of the current run is serial reduction. If that share is
small relative to observed run-to-run variance and the likely overhead of
parallel reduction, record the number and defer this phase; the mechanism can
be validated later directly against slabs.

Two map-backed caveats to design around:

- **Concurrent allocation.** New-infoset inserts (`try_emplace` constructing
  `RegretData`, i.e. two heap vectors) currently happen only in the serial
  reducer. Parallel reducers allocate concurrently, putting allocator arena
  contention on a previously serial path. The benchmark starts from an empty
  solution and creates ~840k infosets, so this cost is front-loaded into the
  measured window. Phase 8 later reduces it to amortized per-bucket slab
  growth.
- **Per-record lookup cost.** Map-backed reduction pays hash + probe +
  `CardsClusterKey` equality per record. Phase 8 slot hints (§15.7.4) remove
  nearly all of it, so scaling curves and shard-count tuning measured now will
  not transfer. Treat them as throwaway and re-tune after Phase 8.

Keep the layout-dependent surface minimal: reducers call one
accumulate-into-storage function per record span. Phase 8 then replaces only
that function, leaving shard assignment, record partitioning, and barrier
structure unchanged. Reduction logic must not reach into map internals (node
handles, iterator reuse, key moves out of records per §10.5) beyond that
boundary.

### 14.1 Motivation

The global flat hash map is not safe for concurrent writers. The current implementation therefore performs serial reduction while workers wait.

Sharding partitions CFR data into independent maps with exactly one writer per shard during reduction.

### 14.2 Basic design

CFR storage is already partitioned by dense `ActionId` into
`vector<ActionBucket>` (§12.3). A shard is therefore a set of whole action
buckets, and one reducer owns every bucket in its shard during reduction:

```cpp
size_t shardId(ActionId action_id) {
    return action_id % n_shards;
}
```

If action-bucket loads are uneven, assign buckets using measured update counts
or sub-shard large buckets by cards-key hash.

The historical alternative — hashing the combined `SKey` into power-of-two
shards — predates action buckets and is obsolete: bucket-based assignment costs
one modulo on a dense integer already stored in every update record, requires
no key hashing, and carries forward unchanged into Phase 8, where a reducer's
accumulation over an owned bucket becomes sequential writes into one contiguous
slab (§15.7.7). The preflop lane of the packed cards key remains a cheap
deterministic sub-shard dimension if individual buckets are too large.

### 14.3 Synchronous execution

1. All workers traverse while all shards are read-only.
2. Workers partition update records by destination shard.
3. Barrier.
4. Each shard is assigned to one reducer worker.
5. Reducers update separate shards concurrently without locks.
6. Barrier.
7. The next traversal phase begins.

No traversal may read a shard while it is being modified.

### 14.4 Ordering and CFR+ semantics

Updates for different infosets are independent and can be reduced in parallel.

Updates for the same infoset are order-sensitive because regret clamping is nonlinear: reordering same-key records changes the training trajectory. With the 2026-07-26 decision to drop bitwise-deterministic acceptance, cross-deal same-key order no longer needs to be preserved; reordering is accepted as stochastic variation, validated by exploitability evaluation (§19). What must still hold:

- per-deal aggregation boundaries (§10.4): duplicate records within one deal, if any exist, are combined before clamping, exactly as today;
- each record is applied exactly once through the unchanged CFR+ clamping formulas.

This relaxation simplifies Phase 7: reducers need one-writer ownership per shard, but no cross-shard or cross-deal ordering discipline.



### 14.5 Serialization and metrics

Serialization, metrics, and checkpoint loading must iterate across all shards/buckets. Their external logical view remains one strategy-regret collection.

### 14.6 Phase 7 acceptance gate

- The §14.0 measurement gate was evaluated and the serial-reduction share recorded before implementation.
- The focused deterministic record test establishes serial-vs-sharded
  reduction equivalence for the same valid multi-action-ID, multi-worker
  record set. Full training-quality equivalence remains the post-Phase-8
  exploitability gate required before changing defaults (§19).
- Code review establishes one-writer ownership; run a concurrency sanitizer when it is available and practical, rather than making it a universal prerequisite.
- Per-deal aggregation boundaries and the CFR+ clamping formulas are preserved (§14.4); cross-deal same-key order is explicitly not required.
- Reduction wall time scales with reducer threads on realistic update volumes, with the concurrent-allocation caveat (§14.0) checked in the profile.
- Worker wait time and context switches decrease.
- Shard-count and scaling results are recorded as provisional; re-measure and re-tune after Phase 8 replaces map-backed accumulation (§14.0).

Closure evidence (2026-07-29): exactly two barriers remain per cycle; the final
focused suite passed 17 tests from 6 suites; and the 21-cell `NTIMING` screen
selected batch 32 / 12 shards at 2.196 s median as the provisional map-backed
winner. Phase 7 implementation/performance work is closed. Production defaults
remain unchanged until the post-Phase-8 quality gate.



## 15. Phase 8: slab-backed buckets and packed cards keys

Moved from the former Phase 5.5 slot. Added 2026-07-17. The packed 128-bit cards
key landed early and is included in the 2026-07-23 combined baseline; its
empty-key validation and old-snapshot contract remain open. The bucket
homogeneity, slab, slot-hint and slab-specific benchmark work has not started.
Phase 5 factored the action history out of every stored key, but the remaining
storage cost is per-infoset payload: each `RegretData` owns two heap vectors, so
the bucket maps reference hundreds of thousands of scattered allocations
(840,511 infosets at the 10M-target run, §4.7). Reshaping lookup metadata cannot
fix payload scatter. Phase 8 merges the payload itself into one contiguous slab
per bucket and reduces the bucket map to an index over that slab.

### 15.7.1 Per-bucket homogeneity invariants

The slab layout depends on two structural facts:

1. **Fixed action count per bucket.** The action history identifies the node, and legal actions depend on stacks, pot, and prior actions — never on hole cards. Every infoset sharing an `ActionId` therefore has the same `n_actions`.
2. **Fixed observed-stage count per bucket.** The action history determines the betting stage, so every cards key looked up in one bucket has the same observed-stage count.

Verify both while building the action registry: record `n_children` and the stage at first sight of each action key and assert equality on every repeated occurrence. A violation must be fatal at initialization; the layout below is meaningless without these invariants.

### 15.7.2 Packed `CardsClusterKey`

Implemented ahead of the slab work. `CardsClusterKeyBytes` stores the complete
key in one `__uint128_t`:

```cpp
class CardsClusterKeyBytes {
    // Low 16 bits: observed-stage count.
    // Next 16 bits: preflop cluster.
    // Remaining 32-bit lanes: flop, turn and river clusters.
    __uint128_t key_bits = 0;
};
```

- The count is encoded in-band because cluster ID `0` is legal.
- Preflop uses 16 bits because its current ordinal range is much smaller than
  the postflop cluster-ID ranges.
- Equality is one raw 128-bit compare; hashing mixes the two 64-bit halves. `gtl` does not hash `__int128` natively — supply the hash functor.
- `CardsClusterKeyArray` remains available for explicit array conversion and
  cold compatibility paths.
- Prefix keys are produced by changing the count and masking unobserved high
  lanes.

Before closing this task, make empty-key `stage()` access reject explicitly and
resolve or version the old count-plus-cluster-vector snapshot payload. The
16-byte current-format round trip alone does not prove old-snapshot
compatibility.

### 15.7.3 Slab-backed bucket layout

```cpp
struct ActionBucket {
    uint32_t n_actions = 0;          // fixed per bucket (§15.7.1)
    uint32_t n_observed_stages = 0;  // fixed per bucket (§15.7.1)
    gtl::flat_hash_map<CardsClusterKey, uint32_t> slot_of;
    vector<double> slab;
    // Slot stride is 2 * n_actions doubles:
    // [regret_sum[0..n), cumulative_strategy_not_norm[0..n)].
};
```

Properties:

- slots are append-only and never deleted; slot indices are stable for the training lifetime;
- the per-infoset `RegretData` object disappears from the training store: its two authoritative vectors (§10.9) become one slab slice, and `RegretData` remains only at serialization/compatibility boundaries;
- accumulate/normalize helpers operate on spans into the slab; the CFR+ clamping formulas are unchanged;
- memory per infoset drops by two vector headers plus two heap blocks with their allocator overhead, and the map value shrinks from a full `RegretData` to 4 bytes;
- slab growth uses amortized doubling; if profiles show reallocation copy cost, switch to fixed-size chained blocks (slot → block/offset arithmetic) rather than pre-pessimizing.

### 15.7.4 Traversal and reduction paths

Traversal (read-only, unchanged phase discipline):

- `slot_of.find(key)`; on a hit, normalize directly from the slab slice into frame storage (§9.6);
- on a miss the infoset does not exist yet: use the uniform strategy and emit the update record with the packed key so reduction can create the slot.

Update records gain a slot hint:

- store the found slot index in the record, with `UINT32_MAX` marking a miss;
- the hint is valid at reduction because slots are append-only and mutation is confined to the reduction phase behind barriers (§14.3): an index resolved against this cycle's read-only snapshot cannot move;
- reduction with a valid hint performs zero hashing — a direct indexed accumulate into the slab; only genuinely new infosets pay find-or-append (insert `key → n_slots`, extend the slab by one stride);
- per-deal aggregation boundaries are unchanged; cross-deal same-key order is not required (§10.4, §14.4).

### 15.7.4a As implemented (2026-10-18 to 2026-10-21)

The slab landed, but without the per-bucket `slot_of` map and without slot
hints. The cards keys a bucket can see are enumerated up front instead of
discovered during training:

- **`CardsKeyRegistry`**, one `CardsKeyRegistrySingle` per (player, stage)
  from the fixed board's stage to the river. Built at startup by enumerating
  every alive hand of the player's range against every board the stage can
  reach (`CollapseFlopsBoardIt`), mapping each through the cluster key map and
  assigning dense ids in first-seen order. The registry owns the cluster key
  map, so cards → key → id is one object.
- **`ActionKeyRegistry`** records, per action id, the child count, the acting
  player and the stage, which are the §15.7.1 invariants. They are recorded at
  first sight but not yet asserted on repeats (task 8.1 open).
- **`ActionBucket`**, one per action id, sized at construction to
  `cards_key_registry.size(stage, player) × n_actions`. Two parallel slabs,
  `regret_values_` and `cum_strat_not_norm_`, each `n_cards_keys × n_actions`
  doubles; a slot is `[cards_key_id × n_actions, +n_actions)` in both. Slots
  are never appended; a never-visited slot is all zeros. `isSlotZero` and the
  visited-slot count in the executable distinguish allocated from visited
  (908,572 / 773,487 at the benchmark). The per-infoset `RegretData` no longer
  exists in the training store.
- **Traversal**: at the start of each deal the worker calls
  `getCardsKeyIds` once per player, which computes the river key and derives
  the earlier stages as prefix sub-keys, then resolves all of them to ids in
  one pass (`cards_key_ids_by_player_[player][stage]`). Every node lookup is
  then `bucket.getRegretValues(cards_key_id)`, a bounds check and a span. No
  miss path: every reachable key has a slot.
- **Update records** carry `action_key_id` and `cards_key_id`, together the
  same information as the former `StrategyKey`, plus the two delta vectors.
- **Reduction**: `accumulateUpdateRecord` is `bucket.accumulateData(id, ...)`,
  a direct indexed CFR+ accumulate. Zero hashing in either phase; the remaining
  per-deal cost is the id resolution, about 4% of samples.
- **Snapshots**: `buildFlatRegretMap` / `importFlatRegretMap` translate between
  the slabs and the flat keyed map through both registries, so the on-disk
  format is unchanged; the packed-key contract of §15.7.5 is still open.

Why the slot map was not needed: with a fixed board the reachable key set per
(player, stage) is small enough to enumerate (474 and 248 hands, 49 turn
boards), so a dense id costs less than a hash lookup and the miss path and
hint machinery of §15.7.4 have nothing to do. The trade is startup enumeration
and zero-filled slots for keys that are never visited, about 15% of slots.

### 15.7.5 Serialization compatibility

The current packed key serializes as a fixed 16-byte payload. The older
representation serialized an `int` count followed by that many `uint32_t`
cluster IDs, so old payloads have lengths 8, 12, 16 or 20 bytes. In particular,
the 16-byte legacy three-stage payload overlaps the size of the new format and
cannot be distinguished reliably without a surrounding format version or an
explicit migration path.

Resolve that contract before calling packed-key snapshot compatibility
complete. The slab snapshot may still expose the old logical count + IDs view,
but loading old snapshots into the packed representation needs a versioned
envelope or a one-time migration tool rather than ambiguous payload guessing.
Rerun the §11.4 old-snapshot round-trip test after choosing that policy.

### 15.7.6 Instrumentation and isolated benchmark

Add counters for slot-map hits/misses, hint coverage during reduction, slab growth/copy events, and slab bytes per bucket. Benchmark this slice alone against the current equal-work reference (§19), after Phase 5.5 span/fixed-buffer cleanup is either accepted or explicitly skipped. Compare direct allocator share, `CardsClusterKey` equality symbols, reduction time, and peak resident memory.

### 15.7.7 Interaction with other phases

- Phase 6 batching is orthogonal: slot hints remain valid at any batch size because validity relies only on the traversal/reduction barrier, not on batch extent.
- Phase 7 reducers own whole buckets, so their accumulation becomes sequential passes over contiguous slabs; see §14.2 for shard assignment.
- After training freezes, per-bucket key sets are static and eligible for minimal-perfect-hash serving artifacts (§16.6).

### 15.7.8 Phase 8 acceptance gate

- Both homogeneity assertions pass over the complete tree and registry.
- Training quality matches the Phase 5 map-backed implementation per §19 exploitability evaluation (bitwise differential comparison dropped 2026-07-26).
- One old snapshot loads and round-trips through packed keys and slabs.
- `CardsClusterKey::operator==` and `memcmp` are absent from the top flat profile.
- Direct allocator share and memory per infoset fall measurably.
- Five clean equal-work runs do not regress the §19 reference beyond its threshold.



## 16. Deferred or conditional optimizations



### 16.1 Direct `intermediate_key -> cluster_id` maps

Implemented as `CardsClusterKeyDirectCache`. Construction joins each
stage-specific `intermediate_key -> canonical_id` table with the corresponding
`canonical_id -> cluster_id` map. Traversal still constructs the observed
intermediate keys, but performs one direct lookup per observed postflop stage
instead of the former double lookup. The cache implements
`ICardsClusterKeyMap`, so the alternative canonical-backed implementation
remains available.

This optimization is included in `hollow-postflop-20260723-041158`; direct-cache
lookup accounts for 3.04% of profile self cycles. Treat that profile as a
combined current-tree baseline rather than isolated Phase 5.5 attribution.

### 16.2 Fixed-flop hand-index caches

The executable has a fixed flop, so preflop/flop cluster prefixes could be precomputed by 1326-hand index. Defer because it specializes a generic path and may be unnecessary once per-sample caching is present.

If later implemented, keep it behind a specialized cache/factory rather than embedding fixed-flop assumptions in the general solver.

### 16.3 Alternative allocator

Benchmarking jemalloc or tcmalloc may quantify allocator contention, but allocator replacement should follow structural allocation reduction. It cannot fix key size, pointer chasing, repeated work, or poor cache locality.

### 16.4 `pow52()` micro-optimization

Use a compile-time power table or incremental multiplication after larger changes. Current direct share is 1.41%, and fixed-array canonical processing may make the call disappear naturally.

### 16.5 Incremental metrics and streaming snapshots

If frequent `--save-every` operation matters:

- avoid allocating a temporary serialized byte vector per key/value;
- stream fields directly;
- write to a temporary file and atomically rename;
- maintain incremental metrics where mathematically straightforward;
- report checkpoint time independently.

This is separate from training throughput.

### 16.6 Minimal-perfect-hash frozen buckets

Once training freezes, each bucket's key set is static. A serving/evaluation artifact could rebuild every bucket as a minimal perfect hash over its packed cards keys (`extern/pthash` is already in-tree and used for the equity data) with the slab reordered to match, eliminating stored keys and probing entirely. Not applicable during training because the key set grows. Defer until a serving-format need exists.

## 17. Testing strategy

Testing should be proportional to the change. The items below are added only when their corresponding phase is implemented; they are not an upfront requirement for the optimization programme.

2026-07-26: deterministic whole-solver differential comparisons referenced below are dropped per §19. Component-level tests (keys, equity, normalization, serialization) are retained; whole-solver equivalence is validated by exploitability evaluation instead.

### 17.1 Minimum tests for the immediate correctness patch

Tests must call production code or observe its outputs. Do not duplicate scheduling, batching, or sampling formulas in test files.

Kept and updated after the Phase 3 `RegretData` trim:

1. normalized regret strategy reflects the latest regret delta;
2. regret deltas do not alter cumulative-strategy sums;
3. the returning and output-buffer normalization overloads are equivalent;
4. binary round-trip preserves both authoritative sum vectors.

Deferred until a direct test is worthwhile (small deterministic solver fixture, exported schedule helper, or counter assertions on `ParallelHollowMCCFR`):

1. Consecutive target traversals advance the worker action RNG.
2. Requests around the OpenMP thread-count boundary execute exactly the requested number of deal samples.
3. Deal/hand scheduling continues correctly across multiple `run()` calls and each deal visits every alive target.
4. One small deterministic solver case still produces the expected updates.

This is the complete required test scope for Phase 0. Unrelated serialization, convergence, and broad randomized tests are not required.

### 17.2 Tests added with later representation changes

Add one narrow test alongside each affected representation:

- bulk card-key API: one full-river lookup produces the four expected prefix keys;
- cached/moved keys: equivalent hash and equality;
- fixed `CardsClusterKey`: lengths one through four plus one old-snapshot round trip;
- action IDs: equal keys receive equal IDs and one bucketed/combined implementation comparison;
- scalar EV or board spans: one vector-versus-scalar/view equivalence case.

Do not rerun snapshot compatibility tests for phases that do not alter serialized data.

### 17.3 Tests added with traversal/update changes

- Persistent frames: one deterministic small-tree comparison of emitted updates.
- Update-record pool: assert deal-wide uniqueness across all target traversals, then run one complete-deal map-versus-record comparison through global reduction.
- Reduction ordering: one focused case confirming per-deal aggregation boundaries; cross-deal CFR+ order checking dropped 2026-07-26 (§14.4, §19).
- Record-span lifetime: one partial-cycle case confirming only participating workers are reduced before their buffers are reused.
- Raw node pointers: rely primarily on the documented tree lifetime and existing traversal regression; use a sanitizer opportunistically rather than creating a large ownership test suite.

Floating-point comparisons should use the project's existing tolerance unless operation order is intentionally preserved exactly.

### 17.4 Tests added with parallel algorithm changes

- Persistent OpenMP region at batch size one: §19 exploitability validation against the serial reference (deterministic comparison dropped 2026-07-26).
- Sharded reduction: one per-deal aggregation/clamping unit case (§14.4) plus §19 exploitability validation against serial reduction (deterministic comparison dropped 2026-07-26).
- Batch size greater than one: exploratory throughput tests first; run a targeted multi-seed quality/convergence comparison only before adopting a larger default.

Full exploitability campaigns, large randomized matrices, and repeated sanitizer runs are optional diagnostic tools, not routine acceptance requirements for every optimization patch.

## 18. Instrumentation to add

Low-overhead counters, enabled only for benchmark/debug builds where appropriate:

- requested deal samples;
- actual deal samples;
- actual target traversals;
- batches and partial batches;
- player-node entries;
- player-node resumes;
- strategy-key constructions;
- cards-key cache hits/misses by stage;
- global regret-map hits/inserts;
- per-deal update-map inserts/duplicate merges before the record refactor;
- update records emitted per target traversal and per deal;
- record-pool and nested delta-vector growth events;
- record count and retained capacity/bytes per worker;
- maximum traversal depth;
- frame-pool growth events;
- normalized-strategy buffer growth events;
- records per reduction shard;
- reduction time versus traversal time;
- checkpoint and metric-scan time.

These counters will show whether structural changes remove work rather than merely moving it between symbols.

## 19. Performance acceptance framework

For Phase 6 and later, use the 2026-07-23 combined state
(`hollow-postflop-20260723-041158`) as the equal-work `NDEBUG` reference:
**6.138 s median** (clean run-only times 6.096/6.138/6.397 s, ~815k targets/s
for 5M target traversals). The 2026-07-27 configuration control (§4.9)
reproduced it at 6.130 s with `NDEBUG`. Without `NDEBUG`, the compiled-in
per-deal collision test produced an 8.156 s median; that is a separate
diagnostic reference, not a performance regression against 6.138 s.

The Phase 2.5 clean 2.5M-deal result in §4.7 (**18.643 s median**, five-run
mean 18.488 s, range 16.129–20.372 s) is the historical Phase 3–5 reference;
retain its full range because that workload showed meaningful system noise.
The 5M-deal / 10M-target result is a scaling reference, not an equal-state
replacement. Phase 2 (§4.6), Phase 1 (§4.5), and the historical 43.374-second
main loop remain earlier reference points.

Performance decision (2026-07-27): there is no universal percentage rejection
threshold. The former 3% rule was not derived from benchmark variance, expected
effect size, or a cost model. Each phase instead records repeated timings and
their spread, absolute and relative changes, the relevant CPU/resource
counters, and whether the intended mechanism worked. Acceptance is
phase-specific; a regression must be reported and justified, but is not
automatically accepted or rejected by one global cutoff.

Determinism decision (2026-07-26): the solver's master RNG (`seed_maker_`) is
seeded from `random_device` with no seed plumbing, so run-to-run bitwise
reproducibility never existed and was never verified. Rather than building it,
deterministic differential acceptance is dropped. Correctness acceptance for
Phase 6+ is focused component/unit tests plus exploitability evaluation of
trained strategies. The exploitability protocol (measurement method, workload,
repeats, regression threshold) is TBD and must be defined before the first
Phase 6/7 acceptance that relies on it. A `--seed` option may still be added
for benchmark repeatability, but it is a convenience, not an acceptance
mechanism.

For each phase:

1. Pass correctness tests (component/unit plus exploitability, per the decision above).
2. Confirm exact deal-sample and derived target-traversal counts.
3. Compare training-only wall time across at least three runs, reporting the
   individual values, median, and spread.
4. Report absolute and relative performance changes and make the acceptance
   decision against the phase's mechanism, quality, and resource goals; do not
   apply a universal percentage cutoff.
5. Confirm memory does not regress unexpectedly.
6. Capture a new `perf stat` and call-graph profile.
7. Update this document's benchmark history.

Suggested long-term, nonbinding targets after rebaselining:

- allocator-related CPU share below 10–15%;
- action-key hashing absent from the traversal profile after action buckets;
- card-key construction/lookup cost reduced by at least half through per-sample caching and fixed storage;
- context switches reduced by at least one order of magnitude after persistent batching;
- main training loop at least 2x faster than the corrected passive Phase 0 baseline, provided convergence quality is unchanged.



## 20. Implementation order and dependencies


| Order | Change                                 | Depends on                    | Risk                        |
| ----- | -------------------------------------- | ----------------------------- | --------------------------- |
| 1     | RNG progression fix                    | None                          | Low, correctness-critical   |
| 2     | `RegretData` cache invalidation        | None                          | Superseded by cache removal |
| 3     | Exact run counts                       | None                          | Medium, scheduling behavior |
| 4     | Sample cursor                          | Exact run counts              | Medium, sampling schedule   |
| 5     | Benchmark instrumentation              | Correct counters              | Low                         |
| 6     | Lazy `RegretData`/update construction  | Correct reduction             | Low                         |
| 7     | Rvalue card-key constructor            | Key tests                     | Low                         |
| 8     | Cached action hash                     | Serialization/hash tests      | Low                         |
| 9     | Raw traversal pointers                 | Tree lifetime proof           | Low/medium                  |
| 10    | Scalar instant regret/terminal utility | Differential tests            | Low                         |
| 11    | Persistent frame state                 | Correct traversal             | Medium/high                 |
| 12    | Persistent worker scratch              | Frame state                   | Medium                      |
| 13    | Per-sample card-key cache              | Worker lifecycle              | Medium                      |
| 14    | Board spans                            | API compatibility             | Medium                      |
| 15    | Lean two-vector `RegretData`           | Explicit delta updates        | Medium; completed           |
| 16    | Update-record vector                   | Uniqueness proof              | Medium/high                 |
| 17    | Fixed `CardsClusterKey`                | Serialization compatibility   | Medium/high                 |
| 18    | Dense action IDs/buckets               | Registry and load design      | High                        |
| 19    | Equity/canonical span and fixed-buffer cleanup | Action buckets, fixed canonical storage | Medium; implemented, accepted 2026-07-23 |
| 20    | Persistent OpenMP region               | Persistent workers, §13.0 instrumentation | High                        |
| 21    | Configurable sync batch                | Persistent region; default deferred to post-Phase-8 convergence validation | High/algorithmic            |
| 22    | Sharded reduction (mechanism validation on map-backed buckets) | Persistent region, action buckets, §14.0 gate | High; tuning provisional until slabs |
| 23    | Slab-backed buckets and packed keys    | Action buckets, update records; triggers Phase 6/7 re-tune | Medium/high                |




## 21. Working checklist



### Correctness

- [x] Fix per-thread action RNG progression.
- [x] Fix `RegretData::accumulateRegretDelta()` cache invalidation.
- [x] Execute exactly requested deal-sample counts and every alive target per deal.
- [x] Replace `preflop_hands_index_` with a global sample cursor.
- [x] Add `RegretData` cache regression test (direct).
- [ ] Add direct integration tests for run counts and sample scheduling (no duplicated formulas); RNG determinism testing dropped 2026-07-26 (§19).



### Low-risk hot-path changes

- [x] Forward action count through global `try_emplace` with explanatory comment.
- [x] Add lazy `MCCFRUpdate` construction.
- [x] Add `StrategyKey(CardsClusterKey&&, const ActionHistoryKey&)` support.
- [x] Cache immutable action hash.
- [x] Use non-owning `const HollowRoundNode*` in traversal frames.
- [x] Remove the temporary instant-regret vector while preserving named experiment points.
- [x] Add scalar player-EV methods.



### Persistent traversal

- [x] Add explicit frame phases.
- [x] Compute player key/strategy once per frame Initialize.
- [x] Retain child state until Finalize.
- [x] Reuse frame capacity across samples.
- [x] Create persistent per-thread worker contexts.
- [x] Move action RNG ownership into each persistent worker and remove the external per-thread RNG vector.
- [x] Add per-deal `(player, stage)` cards-key cache.
- [x] Store one board and pass stage spans.
- [x] Normalize into reusable frame storage.
- [x] Make one worker own all target-player traversals for a sampled deal.
- [x] Generate all four stage keys eagerly from one full-board key per alive player.
- [x] Replace the worker's general `CardSampler` with bit-mask `SimpleCardSampler` community runouts.
- [x] Store the worker pool on `ParallelHollowMCCFR` and append workers on demand.



### Key/data representation

- [~] Prove deal-wide update-key uniqueness across every target traversal; debug assertions exist, acceptance via seeded debug-build runs remains (§19).
- [x] Replace the per-deal map with a reusable worker-owned record pool.
- [x] Replace the `shared_ptr<UpdateData>` handoff with non-owning record spans.
- [x] Preserve deal reduction order and per-deal CFR+ aggregation boundaries for the current one-deal-per-worker cycle.
- [x] Rewrite the hot `EquityCalc` and `CanonicalFormCardsT` paths around spans/fixed buffers; precompute/tooling-only vector seams are deferred.
- [~] Replace `LivePlayersIdx` hash lookup with dense indexing and finish hot-path worker topology cleanup.
- [x] Trim `RegretData` to regret sums and unnormalized cumulative-strategy sums.
- [x] Convert `CardsClusterKey` to array plus observed-stage count (already present by Phase 3).
- [x] Convert canonical intermediate vectors to arrays plus counts.
- [~] Preserve snapshot compatibility; the historical array representation passed, while the early packed-key format still needs a versioned legacy policy.
- [x] Build action-key interning registry.
- [x] Assign dense action IDs before training.
- [x] Convert CFR storage to action buckets.
- [ ] Assert fixed action-count and observed-stage invariants per bucket at registry build.
- [~] Pack `CardsClusterKey` into 128 bits with an in-band observed-stage count; representation landed, empty-key validation and legacy snapshot policy remain.
- [ ] Replace per-infoset `RegretData` objects with per-bucket slabs and slot maps.
- [ ] Carry slot hints in update records.
- [ ] Re-verify old-snapshot round-trip after packed keys and slabs.



### Parallel architecture

- [x] Add the reduction-vs-traversal timing split and batch counters (§13.0).
- [x] Introduce a persistent OpenMP region.
- [x] Per-deal / per-sync worker reset split (§13.2.1).
- [x] Make samples per synchronization configurable (`--samples-per-sync`; default 1).
- [x] Measure serial-reduction share (§4.11, §4.13, §14.0; approximately 26% before `NTIMING`).
- [x] Partition update records by reduction shard (bucket-based `action_id % n_shards`).
- [x] Implement one-writer-per-shard reduction behind `BucketedCFRData::accumulateUpdateRecord`.
- [x] Preserve deal-order reduction and CFR+ clamping formulas (§14.4).
- [x] Pass the final focused `ParallelHollowMCCFR*` suite (17 tests / 6 suites, `NDEBUG` + `NTIMING`).
- [ ] Convergence comparison for batch-size default change (deferred post-Phase-8).
- [ ] Define the exploitability evaluation protocol (§19).



## 22. Benchmark history template

Append one row per accepted phase or material experiment. Record startup, profile, IPC, RSS, and context-switch detail in the matching §4.x section—not in this summary table.


| Date       | Profile                           | Phase       | Threads | Training (s) | Target k/s | Notes                                          |
| ---------- | --------------------------------- | ----------- | ------- | ------------ | ---------- | ---------------------------------------------- |
| Reference  | passive-llm                       | Pre-Phase-1 | —       | 43.374       | ~115       | Historical baseline; see §4.4                  |
| Reference  | active-llm                        | Original    | —       | 142.405      | —          | Dominated by `libgomp` spin; see §4.3          |
| 2026-07-01 | `hollow-postflop-20260701-231056` | Phase 1     | 16      | 38.242       | 130        | 5M target traversals; see §4.5                  |
| 2026-07-01 | `hollow-postflop-20260701-234836` | Phase 2     | 16      | 25.037       | 200        | 5M target traversals; see §4.6                  |
| 2026-07-05 | `hollow-postflop-20260705-161306` | Phase 2.5 A | 16      | 20.668       | 242        | 2.5M deals / 5M target traversals; see §4.7     |
| 2026-07-05 | `hollow-postflop-20260705-161508` | Phase 2.5 B | 16      | 21.592       | 232        | Repeat; attempted 5M script flag was ignored   |
| 2026-07-05 | `hollow-postflop-20260705-165549` | Phase 2.5 C | 16      | 18.643²      | 268        | 2.5M deals; five-run clean median               |
| 2026-07-05 | `hollow-postflop-20260705-165955` | Phase 2.5 scale | 16   | 32.468²      | 308        | 5M deals / 10M targets; five-run clean median  |
| 2026-07-12 | `hollow-postflop-20260712-042118` | Phase 3 experiment | 16 | 9.741²       | 513        | Frame-metadata cleanup experiment; regressed and reverted |
| 2026-07-12 | `hollow-postflop-20260712-043304` | Phase 3 baseline | 16 | 8.935²       | 560        | Reverted/stable baseline after cleanup rollback |
| 2026-07-12 | `hollow-postflop-20260712-044157` | Phase 3 experiment | 16 | 9.137²       | 547        | Cached `CardsClusterKey` hash experiment; regressed |
| 2026-07-12 | `hollow-postflop-20260712-054532` | Phase 4+5 repeat A | 16 | 6.887²       | 726        | Combined state after both Phase 4 and Phase 5 were finished |
| 2026-07-12 | `hollow-postflop-20260712-060808` | Phase 4+5 repeat B | 16 | 8.525²       | 587        | Combined Phase 4+5 repeat; noisy clean timings |
| 2026-07-12 | `hollow-postflop-20260712-061127` | Phase 4+5 repeat C | 16 | 7.481²       | 668        | Combined Phase 4+5 repeat; noisy clean timings |
| 2026-07-21 | `hollow-postflop-20260721-035209` | Phase 5.5 regression | 16 | 10.128²      | 494        | Span/fixed-buffer cleanup; three-run clean median, not accepted before Phase 6/7 |
| 2026-07-23 | `hollow-postflop-20260723-041158` | Phase 5.5 + follow-ups | 16 | 6.138²      | 815        | Three-run clean median; current combined state clears the performance gate |
| 2026-07-26 | `hollow-postflop-20260726-040148` | Phase 6 attempt A | 16 | 14.189²     | 353        | Persistent region + extra barriers; failed §13.4; see §4.8 |
| 2026-07-27 | `hollow-postflop-20260727-010708` | Phase 5.5 diagnostic | 16 | 8.156² | 613 | Without `NDEBUG`; per-deal collision test enabled; see §4.9 |
| 2026-07-27 | `hollow-postflop-20260727-012126` | Phase 5.5 confirmation | 16 | 6.130² | 816 | With `NDEBUG`; reproduces accepted baseline; see §4.9 |
| 2026-07-27 | `hollow-postflop-20260727-100714` | Phase 6 mechanism | 16 | 6.325² | 791 | Persistent region + fast serial reducer; batch 1, serial reduction; validation not win; see §4.10 |
| 2026-07-27 | `hollow-postflop-20260727-104123` | Phase 6 mechanism | 16 | 6.453² | 774 | Batch 1, serial; see §4.11 |
| 2026-07-27 | `hollow-postflop-20260727-112053` | Phase 6 mechanism | 16 | 6.493² | 770 | Batch 1, serial; see §4.11 |
| 2026-07-27 | (combined §4.10–§4.11) | Phase 6 comparison | 16 | 6.462² | 773 | Ten-run batch-one/serial median; not acceptance vs 6.138 s |
| 2026-07-28 | (combined batch-16 sweep) | Phase 6/7 sharded | 16 | 3.196² / 2.721² / 2.547² | — | Batch 16 serial / 8 shards / 16 shards medians; see §4.12 |
| 2026-07-29 | `hollow-postflop-20260729-012444` | Phase 6/7 timed diagnostic | 16 | 3.105² | 1,610 | Batch 16 / 16 shards; median split 2.297 s parallel + 0.808 s reduction (~26%); thermally/scheduler noisy |
| 2026-07-29 | `hollow-postflop-20260729-024548` | Phase 6/7 `NTIMING` confirmation | 16 | 2.485² | 2,012 | Batch 16 / 16 shards; five clean runs; 296,357 context switches |
| 2026-07-29 | `hollow-postflop-20260729-041120` | Phase 6/7 final screen winner | 16 | 2.196² | 2,277 | Batch 32 / 12 shards; three clean screening runs; full matrix in §4.13 |
| 2026-10-18 | `hollow-postflop-20261018-205035` | Phase 8 slabs | 16 | 1.791² | 2,791 | Batch 32 / 12 groups; equal work vs 07-29; `findRegret` gone from profile; see §4.14.1 |
| 2026-10-21 | `hollow-postflop-20261021-214055` | Phase 9, 8 threads | 8 | 1.576² | 3,174 | Batch 32 / 12 groups; one worker per physical core; see §4.14.2 |
| 2026-10-21 | `hollow-postflop-20261021-215433` | Phase 9 dynamic deals | 8 | 1.526² | 3,277 | Timing build; imbalance 1.5 s → 0.25 s; efficiency 96%; see §4.14.3 |
| 2026-10-22 | `hollow-postflop-20261022-001651` | Phase 9 re-tune winner | 8 | 1.437² | 3,481 | Timing build; batch 128 / 24 groups; full matrix in §4.14.5 |


² Clean `ParallelHollowMCCFR::run()` median where repeated run-only timings were available. For the Phase 2.5 rows, profiled `run()` times were 19.488 s and 33.973 s respectively. For the July 12 experiment rows, the profile directories retain profiled `run()` timing; repeated clean run-only timings were captured in the chat/terminal transcript, while `clean-run-times.txt` records whole-process elapsed time.



## 23. Immediate next implementation slice

Phase 8 slabs and the Phase 9 scheduling re-tune are complete (§4.14). The
current best is **batch 128 / 24 groups on 8 threads at 1.437 s median /
3.48M targets/s** (timing build), with 64 / 24 within 1% as the lower-staleness
alternative. Traversal runs at 99% parallel efficiency and reduction is 8.5%
of run(), so scheduling is closed; remaining time is in the traversal code
(§4.14.6).

Benchmark discipline from Phase 9: 8 threads (one per physical core), governor
`performance` for sweeps, `--timing` build for every diagnosis (about 1% cost),
`benchmark_matrix.sh` for batch × group sweeps, and OpenMP settings overridable
from the environment. Five-run medians at this scale have a noise band of about
±0.02 s on run(), so differences under that need more runs.

Open items as of 2026-10-23:

- `ParallelHollowMCCFRWorkerEquityLookupTest.LazyStageLifecycle` throws
  "unknown cards key" in `resetWorkerForDeal` through the stub registry. No
  committed state before this session builds the library, so it cannot be
  bisected; debug directly (`gdb -ex 'catch throw'`).
- The `ParallelHollowMCCFR*` suite after the Phase 9 edits (per-cycle seed
  vectors, non-movable solver, composition-only scheduling test) has not been
  re-run yet.
- Phase 8 tasks 8.1, 8.2 (empty-key validation, snapshot contract) and 8.5.

Next order:

1. Fix or retire the `LazyStageLifecycle` failure and rerun the focused suite.
2. Close Phase 8 snapshot items (8.2, 8.5) and the homogeneity assertion (8.1).
3. Quality comparison (9.6, §19) for batch 64 versus 128 against the production
   default before changing batch 1 / serial reduction.
4. New phase for the traversal code: card pipeline (about 15%),
   `normalizeStrategy` (8%), accessor calls across the library boundary (about
   5%); see §4.14.6. Each is a code change to measure against the 1.437 s cell.

Deferred from Phase 5.5 (not blocking acceptance): precompute combo
`vector<vector<uint8_t>>` enumeration, `PlayerRoundCards` stage-rebuild staging
vectors, `handsAndBoardToCanonical` heap returns on `TwoPlayerEquityMap` lookup.

Keep these bookkeeping items open while doing the cleanup: deal-key uniqueness
acceptance via seeded debug-build runs (§10.2), record-pool growth counters (§10.6),
the dense `LivePlayersIdx` hot-path cleanup (§10.8), direct integration tests
for run counts/sample scheduling (§0.6), and cache hit/miss instrumentation
(§18). Deterministic solver-regression items (§8.8, §9.7, §17.3) are dropped
per §19 (2026-07-26), replaced by the TBD exploitability protocol.

Do not modify the persistent OpenMP, batching, or sharded-reduction mechanisms
while measuring the initial slab-backed storage slice. They are now the fixed
Phase 8 input baseline. The packed cards key, direct cluster cache,
worker-owned lazy equity lookup and action buckets are already part of the
current tree.
