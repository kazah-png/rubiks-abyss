# Roadmap

Each phase lists its content and the criterion that marks it done. Phases are ordered by
dependency, not by ambition: a later phase that relies on an unfinished earlier one is
marked accordingly.

## Phase I - Mathematical foundation (complete)

State model (cubie and facelet), move algebra derived from sticker geometry, validation
against the three reachability constraints, canonical serialisation, deterministic RNG,
uniform random-state sampling.

**Exit criterion:** breadth-first enumeration reproduces the published position counts
(OEIS A080601) and the full test suite passes.

## Phase II - Solver infrastructure (complete)

Search interfaces with explicit contracts, BFS/DFS/IDDFS/IDA*/A*/bidirectional search,
pattern databases, the two-phase solver, benchmarking.

**Exit criterion:** 100 uniformly random states solved and verified; optimality of the
informed searches checked against BFS on shallow problems.

## Phase III - Computational research (complete for the initial release)

Experiment store with a versioned schema, seeded problem sets, benchmark aggregates,
discovery workflow with hypothesis classification.

**Exit criterion:** every experiment record can be rerun from its own metadata and every
hypothesis is reported with its evidence level.

**Remaining work:** richer candidate generation (invariants over longer move words),
statistical tests on length distributions, heuristic comparison studies.

## Phase IV - Formal verification (initial layer complete)

Lean formalisation of facelet permutations, inverse and order laws, group-action laws,
axiom audit.

**Exit criterion:** `lake build` succeeds without `sorry`; axiom audit shows only Lean's
standard axioms.

**Next:** formalise the cubie representation and its refinement to facelets; prove the
coordinate bijections used by the two-phase solver.

## Phase V - Distributed computing (complete for local and LAN use)

Coordinator, workers, retries, timeouts, checkpointed results, documented protocol,
local multi-worker mode.

**Next:** result deduplication across campaigns, per-worker performance tracking,
authentication for untrusted networks.

## Phase VI - Autonomous discovery (foundation)

Hypothesis catalogue and candidate generator implemented; classification into
observation / computational check / proof is enforced.

**Next:** search over parameterised hypothesis families, automatic experiment planning
based on expected information gain, integration with the Lean layer for proven results.

## Phase VII - Graphical environment (foundation)

Isometric software renderer, Win32 shell, move controls, scramble, solve, playback,
statistics in the status line.

**Next:** perspective camera with free rotation, search visualisation, experiment
dashboard, optional Vulkan backend.

## Non-goals for 0.1

* NxN cubes.
* A web front end.
* Optimal solving at depth 20 (God's algorithm) - it needs distributed search and much
  stronger pruning than a two-phase solver.
