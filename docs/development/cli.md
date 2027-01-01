# The `abyss` command line

```
usage: abyss <command> [options]

  solve       solve a cube state with a chosen algorithm
  scramble    generate a random-move scramble or a uniform random state
  validate    classify a state (invalid / unreachable / reachable / solved)
  inspect     print a structural report and a net rendering of a state
  replay      replay a move sequence, verifying every step
  benchmark   run a reproducible batch of solves across algorithms
  experiment  run a declarative experiment file and record the results
  discover    run the automated hypothesis-testing workflow
  analyze     aggregate the experiment database
  export      export database records as JSON or CSV
  version     print version, build and environment information
```

## Global options

| Option | Meaning |
|---|---|
| `--db <path>` | experiment database (default `data/abyss-research.db`) |
| `--cache-dir <path>` | on-disk cache for the two-phase tables |
| `--json` | machine-readable output on stdout |
| `--quiet` | suppress progress messages |

Human-readable output goes to stdout, diagnostics to stderr. JSON mode emits a single
JSON document on stdout; errors still go to stderr so the output stays parseable.

## State input

Every state-taking command accepts one of:

| Form | Example |
|---|---|
| literal | `solved` |
| facelet string | `UUUUUUUUURRR...` (54 letters) |
| hex | `cx1:0011ff...` (or 80 bare hex digits) |
| move list | `moves:R U F'` |
| JSON file | `@state.json` (fields `cp/co/ep/eo`, or `hex`, or `scramble`) |
| random state | `--seed <string>` (uniform over legal positions) |
| scramble | `--scramble "R U F'"` |

## Exit codes

| Code | Meaning |
|---|---|
| 0 | success |
| 1 | the operation failed (no solution, verification failure, IO error) |
| 2 | malformed command line or unparseable state specification |
| 3 | the supplied state is not a legal cube position |
| 4 | the request is outside the implemented scope |

## `solve`

```bash
abyss solve --scramble "R U R' U' F2 D" --algorithm kociemba --json
abyss solve --seed demo-1 --algorithm ida-star --max-depth 10
abyss solve --state cx1:... --record --db runs.db
```

Options: `--algorithm`, `--metric`, `--max-depth`, `--max-nodes`, `--max-seconds`,
`--record`, `--db`, `--json`, `--quiet`.

Unknown algorithms are rejected with exit code 2 and the list of known names.

## `benchmark`

```bash
abyss benchmark --algorithms kociemba,ida-star --states 20 --seed bench-1 \
    --distribution uniform --csv report.csv --db runs.db
```

The same seeded problem set is used for every algorithm. `--distribution scramble`
switches to random-move scrambles (documented in the report, never mixed silently).

## `experiment`

```bash
abyss experiment run --config experiments/configurations/kociemba-baseline.json
abyss experiment list --db runs.db
```

The configuration file is declarative (`algorithm`, `states`, `seed`, `distribution`,
`scramble_length`, `max_depth`, `max_seconds`, `metric`) and is translated into the same
machinery the benchmark uses, so there is one execution path.

## `discover`

```bash
abyss discover --samples 25 --candidates --json
abyss discover --hypothesis parity-lock --samples 100 --db runs.db
```

Output classifies each hypothesis as `supported`, `falsified` or inconclusive and tags
the evidence level (`observation`, `computationally-verified`). No output claims a
proof.

For `quarter-turn-order`, the procedure exhaustively checks the six clockwise
quarter turns, regardless of `--samples`. It records the first return to the
solved state (not just whether the fourth power is the identity). On success,
JSON lists the six orders under `data.orders`.

## `analyze` and `export`

```bash
abyss analyze --db runs.db --json
abyss export --db runs.db --table solves --format csv --out solves.csv
```

The aggregate report includes `mean_length`, `median_length`, minimum and
maximum solution length, `mean_seconds`, `median_seconds`, total runs and
verified count for each stored algorithm label. Both medians sort their own
numeric column and average the two middle values when the number of rows
is even. Like the existing means, they describe **all** stored solve rows
(including unverified ones), not just verified successes as in a successful
benchmark batch. There is no 1,000-row retrieval cap, no migration, and an
empty store has an empty algorithm list. The text report shows the same
medians rounded to two decimal places.

Both CSV and JSON exports include the complete selected table, not a
fixed maximum of 100,000 rows. Export still materializes its payload, so
large exports require adequate memory. An output write/close error produces
a failure exit code instead of a successful "wrote" message. The file
destination must be separate from the source database and its SQLite
`-wal`, `-shm` and `-journal` sidecars. The command checks normalized
paths and existing filesystem identities (including hard links) before
opening the database and again before publishing the output. File exports
accept only absent paths or ordinary files with write permission bits; all final symlinks
and other special entries are rejected. The complete payload is written and
closed in a uniquely reserved sibling staging directory before a same-filesystem
rename. Existing ordinary permission bits are retained, and other hard links
to the prior file retain their prior bytes. If staging or rename fails, the
prior destination is not truncated. The stage is cleaned up on normal failure;
a process crash can leave a temporary directory. Best-effort size/time/mode
and parent-path checks detect common intervening edits but are not a lock or
a guarantee against concurrent/adversarial filesystem replacement. Ownership,
ACLs and crash durability are not preserved or promised. Standard output still
streams directly and shell redirection occurs before the command starts.

## `inspect` and `validate`

A syntactically valid hex/JSON document can contain malformed cubie arrays.
Inspection still succeeds and retains their canonical hex, raw arrays and
validation issues, but reports `facelets: null` and `net: null` in JSON
(or an unavailable-net message in text). JSON validation likewise returns
null facelets both at the top level and in its nested state, with exit code 3.
This prevents the low-level modulo projection from displaying a different
cube as the input. A structurally well-formed unreachable arrangement still
has exact facelets and a net, although validation returns exit code 3.

## `replay`

```bash
abyss replay --state cx1:... --moves "R U R' U'" --json
```

Applies the sequence step by step, reports the state after each move and exits with 0
only when the final state is solved. Used by the cluster worker as an independent check
of every solution. Structurally invalid cubie arrays are rejected before
any move with exit code 3 and no JSON steps; well-formed unreachable
arrangements may still be replayed for diagnosis and cannot solve.

## `version`

```bash
abyss version --json
```

Reports the version, environment string, solver list and capability flags.
