# Architecture

## Dependency graph

```
apps/cli          apps/visual
    |                  |
    +------+-----------+-----------+
           |                       |
      discovery                  data
           |                       |
        algorithms -----------------+
           |
         core
```

Rules enforced by layout and review:

* `core` depends on nothing but the standard library. No IO, no UI, no database.
* `algorithms` depends only on `core`. A solver never opens a file.
* `data` and `discovery` may depend on both; they own persistence and orchestration.
* Applications own argument parsing, formatting and the event loop. They contain no
  cube mathematics: the visual app, for instance, gets a `CubieCube` and hands it to
  `core::to_facelet` before rendering.
* `cluster` (Rust) and `prover` (Lean) are separate components. The cluster drives the
  CLI, the prover receives generated tables; neither embeds the engine.

## Modules

| Target | Directory | Responsibility |
|---|---|---|
| `abyss_core` | `core/` | geometry, cubie state, facelets, validation, RNG, JSON, serialisation |
| `abyss_algorithms` | `algorithms/` | search, heuristics, two-phase solver |
| `abyss_data` | `data/` | records, SQLite store, CSV/JSON export |
| `abyss_discovery` | `discovery/` | hypothesis catalogue, candidate generator, classification |
| `abyss_visual` | `apps/visual/` (library) | scene construction, rasteriser, session |
| `abyss_cli` | `apps/cli/` | the `abyss` executable |
| `abyss_visual_app` | `apps/visual/src/main.cpp` | the `abyss-visual` executable |

## State flow through a solve

1. `abyss` parses `--state`/`--scramble`/`--seed` into a `CubieCube`
   (`cli.cpp: parse_state_specification`).
2. `core::validate` classifies it; unreachable input is rejected with exit code 3.
3. A solver is constructed by name (`make_solver`) and returns an
   `algorithms::Solution` containing moves **and** search statistics.
4. `algorithms::verify_solution` re-applies the moves; the result is only reported as
   `solved` when that check passes.
5. If recording is enabled, a `data::Experiment` plus one `data::SolveRecord` per solve
   are written inside the same process.

## Threading

* The engine is single-threaded and free of global mutable state except the lazily
  built, immutable move/table singletons (function-local statics).
* `TableRepository` is guarded by a mutex and shares one immutable table set per
  process.
* The cluster's coordinator is the only component that spawns threads; workers are
  separate processes (or threads in `--local` mode, each driving its own CLI process).

## Error handling

| Layer | Mechanism |
|---|---|
| Engine | total functions, no exceptions on the hot path; invalid input is classified |
| Algorithms | `SolveStatus` values, never exceptions for search outcomes |
| Data | `DatabaseError` (a `std::runtime_error`) for IO failures |
| CLI | catches at the boundary, prints to stderr, maps to documented exit codes |

## What is deliberately *not* here

No NxN generalisation, no GPU backend, no network solver service, no plugin system.
Each would be a redesign rather than an increment; the roadmap documents them instead
of shipping stubs.
