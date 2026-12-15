# The two-phase solver

## Idea

Let `G1 = <U, D, R2, L2, F2, B2>` be the subgroup of positions with untwisted
corners, unflipped edges and the four middle-slice edges in the middle slice.

* **Phase 1** drives an arbitrary position into `G1` using all 18 face turns.
* **Phase 2** solves inside `G1` using the ten subgroup moves.

Phase 1 is described by coordinates whose ranges multiply to `2187 * 2048 * 495`;
phase 2 by `8! * 8! * 4!`.

## Coordinates

| Coordinate | Size | Definition |
|---|---|---|
| twist | 2187 | base-3 digits of `co[0..6]`; `co[7]` is forced |
| flip | 2048 | bits of `eo[0..10]`; `eo[11]` is forced |
| slice | 495 | which four positions hold the slice edges (0 = solved) |
| corner permutation | 40320 | Lehmer rank of `cp` |
| UD edge permutation | 40320 | Lehmer rank of `ep[0..7]` |
| slice permutation | 24 | Lehmer rank of `ep[8..11] - 8` |

Every coordinate is a bijection between cubie states and integers, which is what makes
the derived tables exact rather than approximate. `algorithms/tests/test_kociemba.cpp`
round-trips all six coordinates and rebuilds phase-2 states from their permutations.

## Tables

| Table | Size | Purpose |
|---|---|---|
| move tables | 1.8 MB | coordinate transitions for the 18 / 10 moves |
| `twist_flip` | 4.5 MB | exact distance to the phase-1 goal |
| `twist_slice` | 1.1 MB | second phase-1 bound |
| `corner_slice` | 0.97 MB | phase-2 bound |
| `edge_slice` | 0.97 MB | phase-2 bound |

About 9.3 MB, built in about 0.45 s on the reference machine and cacheable on disk
(`--cache-dir`). The pruning tables are produced by breadth-first search from the goal,
so every entry is the *exact* distance inside its projection: admissible and consistent
by construction.

## Search scheme

```text
for d1 in [lower_bound .. max_phase1_depth]:
    enumerate every phase-1 path of exactly d1 moves
    sort endpoints by their phase-2 lower bound
    for each endpoint:
        budget := (best_total - 1 - d1) or phase2_initial_budget
        run phase-2 IDA* to that budget
        keep the best verified total
```

Phase-1 endpoints per depth are capped (`Config::max_phase1_leaves`) so pathological
inputs terminate. Limits, cancellation and statistics behave exactly as for the other
solvers: budget exhaustion returns a status, never a truncated answer.

## Guarantees

* **Complete** on every reachable state within the total-length budget.
* **Not proven optimal.** The length is minimal among the solutions this two-phase
  search examines; a shorter solution may leave `G1` later.

Observed on 100 uniformly random states in this repository:

| Metric | Value |
|---|---|
| mean length | 20.04 HTM |
| median / max | 20 / 22 HTM |
| mean time | 0.17 s |
| p95 / max time | 0.28 s / 0.31 s |

These are observations, not theorems. No 20-move guarantee is claimed anywhere.

## Verification

Every solution is re-applied to its start state before being returned;
`kociemba_solves_random_states_with_verification` also checks that the length is at
least the phase-1 lower bound and at most the configured maximum.

## Reproducing

```bash
abyss solve --seed demo-1 --algorithm kociemba --json
abyss benchmark --algorithm kociemba --states 100 --seed bench-1 --db runs.db
abyss analyze --db runs.db
```
