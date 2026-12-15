<div align="center">

<img src="assets/branding/banner.svg" alt="RUBIK'S ABYSS" width="760">

**An autonomous computational research platform for the 3x3x3 cube.**

Group theory - search algorithms - pattern databases - formalisation - distributed experiments

[![CI](https://github.com/kazah-png/rubiks-abyss/actions/workflows/ci.yml/badge.svg)](https://github.com/kazah-png/rubiks-abyss/actions/workflows/ci.yml)
[![License](https://img.shields.io/badge/license-Apache--2.0-blue.svg)](LICENSE)
[![C++23](https://img.shields.io/badge/C%2B%2B-23-informational.svg)](CMakeLists.txt)
[![Lean 4](https://img.shields.io/badge/Lean-4-informational.svg)](prover/lakefile.lean)

</div>

---

## What this is

Rubik's Abyss is a research platform, not a solver demo. It provides

* a **mathematically exact cube engine** whose move tables are *derived* from the 3D
  geometry of the stickers rather than transcribed from elsewhere;
* a **verified search stack** (BFS, DFS, iterative deepening, IDA\*, A\*, bidirectional
  search) together with pattern databases and an honest statement of what each
  algorithm guarantees;
* a **two-phase (Kociemba-style) solver** that solves uniformly random states in about
  20 moves (mean 20.0, max 22 over 100 random states, mean 0.17 s on a laptop);
* a **reproducible experiment pipeline**: seeded problem sets, an SQLite store with a
  versioned schema, CSV/JSON export, and a benchmark harness that refuses to compare
  algorithms on different problem distributions;
* an **automated discovery workflow** that tests hypotheses on sampled states and
  records whether a claim survived, was falsified, or is a conjecture;
* a **Lean 4 formalisation** of the move algebra with machine-checked laws;
* a **distributed execution layer** (coordinator + workers over a documented line
  protocol) with checkpointing and retries;
* a **native graphical environment** (software rasteriser + Win32 shell) that consumes
  engine state through a defined interface.

The project is deliberately explicit about the difference between *empirical
observation*, *computationally verified property* and *formally proven theorem*.

## Status at a glance

| Subsystem | State | Notes |
|---|---|---|
| ABYSS-Core (state, moves, validation, serialisation, RNG) | implemented, tested | 50 unit and property tests |
| ABYSS-Algorithms (BFS, DFS, IDDFS, IDA\*, A\*, bidirectional) | implemented, tested | optimality checked against BFS |
| ABYSS-Heuristics (pattern databases, max-combination, caching) | implemented, tested | admissibility and consistency tested |
| ABYSS-Kociemba (two-phase) | implemented, tested | near-optimal, not proven optimal |
| ABYSS-Data (SQLite, JSON, CSV) | implemented, tested | schema v1, DDL embedded at configure time |
| ABYSS-Discovery (hypotheses, candidates, falsification) | implemented | computational evidence only |
| ABYSS-Prover (Lean 4) | implemented | finite, computable proofs; no Mathlib |
| ABYSS-Cluster (coordinator, worker, protocol) | implemented, tested | local multi-worker verified end to end |
| ABYSS-Visual | implemented | isometric software renderer + Win32 shell |
| ABYSS-CLI | implemented, integration-tested | 10 end-to-end tests |
| ABYSS-Bench | implemented | CLI benchmark, seeded datasets, aggregates |

Nothing in this table is a placeholder: every row has source code and tests, and the
limits of each subsystem are documented where the claim is made.

## Quick start

```bash
git clone https://github.com/kazah-png/rubiks-abyss
cd rubiks-abyss

cmake -S . -B build -DCMAKE_BUILD_TYPE=Release   # C++23, CMake >= 3.28
cmake --build build
ctest --test-dir build --output-on-failure
```

On Windows run the same commands from a Developer Command Prompt (or after calling
`vcvars64.bat`); on Linux any C++23 compiler works (GCC 13+, Clang 17+). Presets for
Debug, Release, RelWithDebInfo, ASan, UBSan and Benchmark configurations are in
`CMakePresets.json`.

### Solve something

```bash
$ abyss scramble --length 25 --seed demo
R' L U' F' L2 D B' U' L2 R2 F' U D2 R2 B2 U' L F2 D' R B' U2 R2

$ abyss solve --scramble "R U R' U' F2 D" --json
{
  "algorithm": "kociemba",
  "metric": "HTM",
  "status": "solved",
  "solution": "D' F2 U R U' R'",
  "length": 6,
  "verified": true
}

$ abyss validate --state solved
status:     solved
twist sum:  0 (mod 3)
flip sum:   0 (mod 2)
parity:     corners 0, edges 0
```

Commands: `solve`, `scramble`, `validate`, `inspect`, `replay`, `benchmark`,
`experiment`, `discover`, `analyze`, `export`, `version`. Exit codes are documented in
[docs/development/cli.md](docs/development/cli.md).

### Run an experiment

```bash
abyss benchmark --algorithms kociemba,ida-star --states 20 --seed bench-1 --db runs.db
abyss analyze --db runs.db
abyss export --db runs.db --table solves --format csv --out solves.csv
```

Every row carries the algorithm, configuration, seed, software version, environment,
timing and a `verified` flag that is set only after the returned sequence has been
re-applied to its start state.

### Formal side

```bash
cd prover && lake build
```

Proves, among others: the exported sticker tables are permutations; a move followed by
its inverse fixes every sticker; quarter turns have order four; and any scramble
followed by its inverse returns to the starting state. `Abyss/Verification/Audit.lean`
prints the axioms each theorem depends on (only Lean's standard axioms).

### Distributed experiments

```bash
cd cluster && cargo build --release
target/release/abyss-coordinator --local 4 --tasks tasks.example.tsv --results out.tsv \
    --abyss ../build/apps/cli/abyss
```

`--local N` runs N in-process workers; omit it to listen for `abyss-worker` connections
(protocol in [docs/distributed_computing/protocol.md](docs/distributed_computing/protocol.md)).

### Visual environment

```bash
abyss-visual                    # interactive window (Windows)
abyss-visual --render cube.ppm --scramble "R U F2 L D" --size 640x480
```

## Architecture

```
                 +----------------------------------------------+
                 |  apps: cli . visual                          |
                 +---------------+------------------------------+
                                 |   (state in, state out - no math in the UI)
        +------------------------+-------------------------+
        |                        |                         |
+-------v-------+      +---------v--------+      +---------v--------+
|  discovery    |      |   algorithms     |      |      data        |
|  hypotheses   |----->| bfs ida* astar   |      | sqlite . json    |
|  falsification|      | kociemba . pdb   |      | csv . records    |
+-------+-------+      +---------+--------+      +---------+--------+
        |                        |                         |
        +------------------------+-------------------------+
                                 |
                        +--------v--------+
                        |      core       |  state . moves . geometry
                        |  (no IO, no UI) |  validation . serialisation
                        +-----------------+
```

The dependency direction is enforced by target layout: `core` depends on nothing else;
`algorithms` depends only on `core`; `data` and `discovery` depend on both; applications
sit on top. The Rust cluster and the Lean project are independent components that talk
to the engine through the CLI and through generated tables.

## Selected engineering decisions

* **Move tables are derived, not transcribed.** The engine places the 54 stickers in 3D
  integer space, rotates the stickers of one layer, and *derives* the cubie permutation
  and orientation tables from the resulting sticker permutation
  ([core/src/geometry.cpp](core/src/geometry.cpp)). The laws (`U^4 = 1`, inverse moves,
  parity invariants) are then consequences of the geometry rather than assumptions.
* **The engine is validated against published mathematics.** Breadth-first enumeration
  reproduces the known number of positions at each distance (OEIS A080601:
  1, 18, 243, 3240, 43239, ...). That test is part of the suite
  ([algorithms/tests/test_bfs.cpp](algorithms/tests/test_bfs.cpp)).
* **Every solution is re-verified.** No solver result leaves the library without being
  re-applied to the start state; a mismatch is reported as `verification_failed`
  instead of an answer.
* **Optimality claims are explicit.** `BreadthFirstSolver` and `IDAStarSolver` claim
  optimality; `KociembaSolver` explicitly does *not* (it is minimal within the scanned
  two-phase scheme), and `BidirectionalSolver` documents that its result can be one
  move longer than optimal.
* **Experiments are reproducible by construction.** Seeded problem sets, versioned
  schema, environment capture, identical problem distributions across algorithms, and
  results appended as they arrive so an interrupted campaign can be resumed.

## Performance snapshot

Release build, single thread, 12-core desktop
(`abyss benchmark --algorithm kociemba --states 100 --seed bench-1`):

| Metric | Value |
|---|---|
| States solved | 100 / 100 |
| Mean solution length | 20.04 HTM |
| Median / max length | 20 / 22 HTM |
| Mean time per solve | 0.17 s |
| p95 / max time | 0.28 s / 0.31 s |
| Two-phase table build | 0.45 s (9.3 MB, cacheable on disk) |

Methodology and comparison rules: [docs/performance/methodology.md](docs/performance/methodology.md).

## Research roadmap

| Phase | Content | Exit criterion |
|---|---|---|
| I - Foundation | state model, moves, validation, serialisation, RNG | position counts match A080601 (done) |
| II - Solver infrastructure | search interfaces, IDA\*, pattern databases, two-phase solver, benchmarks | 100 random states solved and verified (done) |
| III - Computational research | experiment store, discovery workflow, heuristic comparisons | hypotheses classified with evidence (done) |
| IV - Formal verification | Lean definitions, laws, axiom audit | `lake build` proves the laws (done) |
| V - Distributed computing | coordinator, workers, retries, checkpoints | local multi-worker run verified (done) |
| VI - Autonomous discovery | candidate generation, falsification, conjecture ranking | initial generator implemented; broader search next |
| VII - Graphical environment | renderer, interaction, playback, dashboards | isometric viewer + Win32 shell (done); 3D backend planned |

Details, dependencies and next milestones: [ROADMAP.md](ROADMAP.md).

## Known limitations

* The two-phase solver is **near-optimal**, not optimal; no 20-move guarantee is claimed
  and none should be inferred from observed lengths.
* IDA\* and A\* are complete but exponential: practical to roughly 10-12 HTM.
* The visual application renders an isometric projection with a software rasteriser;
  there is no Vulkan backend (no Vulkan SDK was available in the reference environment)
  and no free camera rotation yet.
* The Lean development covers the **facelet permutation algebra**, not the cubie-level
  engine. The C++ engine is therefore *not* claimed to be formally verified; the
  trusted computing boundary is documented in
  [docs/formal_verification/boundary.md](docs/formal_verification/boundary.md).
* Discovery is a hypothesis-testing workflow with a fixed catalogue plus a candidate
  generator - not "autonomous mathematical intelligence".
* Search is single-threaded; the engine is allocation-conscious and cache-friendly, but
  parallel search strategies are future work.
* Only the 3x3x3 cube is modelled. NxN support is an explicit non-goal for version 0.1.

## Documentation

| Topic | Document |
|---|---|
| Cube conventions (faces, corners, edges, orientation) | [docs/mathematical_foundations/conventions.md](docs/mathematical_foundations/conventions.md) |
| Architecture and dependency rules | [docs/architecture/overview.md](docs/architecture/overview.md) |
| Search algorithms and their guarantees | [docs/algorithms/search.md](docs/algorithms/search.md) |
| Two-phase solver | [docs/algorithms/kociemba.md](docs/algorithms/kociemba.md) |
| Data formats and schema | [docs/data_formats/schema.md](docs/data_formats/schema.md) |
| Formal verification boundary | [docs/formal_verification/boundary.md](docs/formal_verification/boundary.md) |
| Performance methodology | [docs/performance/methodology.md](docs/performance/methodology.md) |
| Cluster protocol | [docs/distributed_computing/protocol.md](docs/distributed_computing/protocol.md) |
| Experiment reproducibility | [docs/experiments/reproducibility.md](docs/experiments/reproducibility.md) |
| Building, CLI, visual app | [docs/development/](docs/development/) |

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md). Research proposals are welcome as issues using
the research proposal template; claims must come with the experiment that supports them,
and "it works on my machine" is not a benchmark methodology.

## License

Apache-2.0. See [LICENSE](LICENSE) and [NOTICE](NOTICE). SQLite is vendored as public
domain software; see [third_party/README.md](third_party/README.md).
