# Search algorithms

All solvers implement `algorithms::Solver`:

```cpp
class Solver {
public:
  virtual std::string_view name() const noexcept = 0;
  virtual SolveContract contract() const = 0;      // complete? optimal? limits?
  virtual Solution solve(const CubieCube&, const SolveOptions&) = 0;
};
```

`SolveOptions` carries a depth bound, a node budget, a wall-clock budget and a
`std::atomic<bool>` cancellation flag. Running out of budget returns a status
(`DepthLimit`, `NodeLimit`, `TimeLimit`, `Cancelled`) - never an exception and never
a silently truncated solution.

Every solver runs the same epilogue: the move sequence is re-applied to the start
state (`verify_solution`). If the result is not solved, the status becomes
`VerificationFailed` and the moves are discarded. This makes a solver bug a loud
failure rather than a plausible-looking wrong answer.

## Guarantees

| Solver | Complete | Optimal | Practical depth | Notes |
|---|---|---|---|---|
| `BreadthFirstSolver` | yes | yes | 7 (memory bound) | stores every visited state |
| `IterativeDeepeningSolver` | yes | yes | 8 | re-expands each iteration |
| `DepthFirstSolver` | no | no | 10 | first solution found, baseline only |
| `IDAStarSolver` | yes | yes (admissible h) | 10-12 | depth-first with a heuristic bound |
| `AStarSolver` | yes | yes (admissible h) | 10 | stores open and closed sets |
| `BidirectionalSolver` | yes | within one move | 7-8 | alternating frontiers |
| `KociembaSolver` | yes (legal input) | **no** | all | two-phase, near-optimal |

"Optimal" always means "minimal HTM length among the solutions the algorithm is able
to consider", which for BFS/IDDFS/IDA*/A* is the true minimum over all sequences. The
two-phase solver's guarantee is weaker and is stated explicitly in
[kociemba.md](kociemba.md).

## Uninformed baselines

BFS and iterative deepening exist for two reasons: they are the ground truth used to
test the informed algorithms, and benchmarks must compare algorithms on identical
problem distributions. `abyss benchmark --algorithms kociemba,bfs` uses one seeded
problem set for every algorithm and records the distribution in the experiment JSON.

## IDA*

```text
bound := h(start)
loop:
  if dfs(start, bound) -> solution
  bound := bound + 1
```

The depth-first walk prunes a branch when `h(state) > remaining`. With `h = 0` the
algorithm degenerates to iterative deepening; the platform keeps both because the
uninformed variant is a useful control.

### Heuristics

`algorithms::Heuristic` reports a lower bound in half turns with explicit metadata:

| Heuristic | Admissible | Consistent | Memory |
|---|---|---|---|
| `MisplacedCubiesHeuristic` | yes | yes | - |
| `OrientationHeuristic` | yes | yes | - |
| `CubieSubsetDatabase` (corners 1..5) | yes | yes | up to ~0.5 MB |
| `CubieSubsetDatabase` (edges 1..5) | yes | yes | up to ~3 MB |
| `MaxHeuristic` | iff all parts | iff all parts | sum of parts |
| `CachedHeuristic` | inherited | inherited | bounded table |

The two inexpensive baselines count misplaced (position or orientation) corners
and edges, or only nonzero corner twists and edge flips. Each face turn in HTM
changes four corner and four edge positions, with no orientation change outside
that support. Hence each count can fall by at most four per move. For either
pair of counts (c,e), `max(ceil(c / 4), ceil(e / 4))` is a lower bound.
Each ceiling changes by at most one across one turn, as does their maximum;
both baselines are consistent. The standalone A* and IDA* defaults use the
misplaced bound. The older division by two of the combined misplaced count was
not admissible: every single face turn yielded four despite true distance one.
The exhaustive shallow regression checks all 46,741 distinct states through
depth four and all 841,338 outgoing turns for both bounds, in addition to
bounded solver comparisons. It is a computational check of the implementation,
not a new formal theorem or claim of deep optimality.

Pattern databases are built by breadth-first search over the *projection* of the state
onto the chosen cubies (positions and orientations). Because the projection transition
is deterministic and each move changes it by at most one, the resulting distance is an
admissible and consistent bound.

Combination is `max`, never `sum`: two admissible heuristics that count overlapping
moves cannot be added without losing admissibility. The API makes this the only
combination primitive.

A*'s cost table and the bounded heuristic cache compare complete
`CubieCube` values: the 64-bit hash selects a bucket, not the identity
of a position. Equal hashes no longer imply equal states. The cached
heuristic may evict any entry when full; capacity zero evaluates the
underlying heuristic without storing results (each request is a miss).
This does not change admissibility or move ordering. A* memory estimates
now include the full key and cost payload, plus estimated table overhead.

## Memory accounting

`SearchStats::peak_memory_bytes` is filled by the algorithms that own large structures
(BFS, bidirectional, A*, two-phase tables). IDA* reports the heuristic's own footprint.

## Cancellation and limits

Limits are checked every node the search expands; the time budget is sampled every
4096 expansions to keep the check cheap. `Limits::exhausted()` sets the corresponding
flag, and every solver maps that flag to the right `SolveStatus`.

## Tests

`algorithms/tests/test_search_variants.cpp` compares IDA*, A*, iterative deepening and
bidirectional search against breadth-first distances on shallow scrambles, and asserts
that every variant rejects unreachable input. `test_bfs.cpp` additionally reproduces
the published position counts, which validates the move generator itself.
