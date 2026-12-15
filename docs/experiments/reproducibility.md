# Reproducibility

A result is reproducible when another person can rerun the same experiment and obtain
the same observations. The platform is built around that requirement.

## What a record contains

Every experiment stores:

* the algorithm and metric,
* the complete configuration (depth bounds, node/time budgets, distribution, size),
* the seed string (hashed deterministically to a 64-bit RNG state),
* the software version (compiled in),
* the environment string (OS, compiler, core count),
* start time and duration,
* the problem distribution and, for benchmarks, the generated states,
* the outputs: solution, length, node counts, timings, verification flag.

`abyss benchmark --db runs.db` writes one experiment row per algorithm **plus** one
`solves` row per state. `abyss export` produces JSON or CSV with the same fields.

## Determinism

* The RNG is xoshiro256** seeded through splitmix64 from the seed string; it is written
  in this repository and does not use `<random>` distributions, whose algorithms are
  implementation-defined.
* Move generation, table construction and search order are deterministic for a given
  build.
* Wall-clock times are obviously not deterministic; solution lengths and node counts
  are.

Verify with:

```bash
abyss benchmark --algorithm kociemba --states 5 --seed fixed --json > a.json
abyss benchmark --algorithm kociemba --states 5 --seed fixed --json > b.json
diff <(grep -v elapsed a.json) <(grep -v elapsed b.json)   # identical
```

## Distributions

Two problem distributions are supported and always labelled:

| Distribution | Meaning | When to use it |
|---|---|---|
| `uniform` (default) | uniform random reachable state (`core::random_state`) | solver comparisons |
| `scramble` | random-move scramble of length L | reproducing "human" scrambles |

Mixing them inside one comparison is a methodology error; the record makes the
distribution explicit precisely so nobody has to guess.

## Resuming

Benchmarks are batched; the cluster appends results as they arrive and skips completed
task ids on restart. For long campaigns, prefer the cluster to a single CLI invocation
so a crash costs one task rather than the whole run.

## Archival

The SQLite file plus the JSON export are the archival artifact. The schema is versioned
and the DDL lives in `data/schema/schema.sql`; a future schema version will ship a
migration rather than reinterpreting old rows.
