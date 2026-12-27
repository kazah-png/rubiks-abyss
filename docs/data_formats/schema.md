# Data formats and schema

## State serialisation

Two canonical forms exist; equal states always produce identical text.

```json
{
  "format": "abyss.cubie",
  "version": 1,
  "cp": [0, 1, 2, 3, 4, 5, 6, 7],
  "co": [0, 0, 0, 0, 0, 0, 0, 0],
  "ep": [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11],
  "eo": [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]
}
```

Hex form: `cx1:` followed by the 40-byte canonical layout in lowercase hex
(`cp`, `co`, `ep`, `eo`, one byte each). The CLI accepts both plus the 54-letter
facelet string and `moves:<sequence>`.

The facelet form uses the fixed URFDLB colour frame. Its six centre stickers
must match their face letters, and each corner and edge cubie must occur
exactly once. Equal counts of the six colours alone do not guarantee this:
duplicated pieces and permuted centres are structural errors rather than
valid cubie states. A structurally valid but unreachable cube (one flipped
edge, one twisted corner, or mismatched permutation parities) still converts
and can be inspected with the reachability report.

The decoder accepts omitted `format` and `version` for older state documents. If
present, they must be the string `abyss.cubie` and numeric version 1 respectively.
Each cubie array must have the prescribed length and contain finite, whole-valued
numbers in the byte range 0–255; fractions, booleans and out-of-range numbers are
malformed, not silently converted. Decoding still preserves structurally invalid
byte states for validation and inspection, rather than treating reachability as
a file-format requirement.

## Experiment store

SQLite, schema version 1 (`data/schema/schema.sql`, embedded at configure time so the
DDL has exactly one source of truth). `PRAGMA journal_mode = WAL` and foreign keys are
enabled on open. Text retrieval preserves SQLite's returned UTF-8 byte length,
including embedded NULs and empty strings. This avoids silently truncating
previously stored labels and identifiers when reading or exporting records.
Normal generated identifiers and cube-state formats remain unchanged.

### `experiments`

| Column | Type | Notes |
|---|---|---|
| `id` | TEXT PK | `exp-<microseconds>-<random>` |
| `name` | TEXT | human label |
| `kind` | TEXT | `solve`, `benchmark`, `discovery`, `validation` |
| `algorithm` | TEXT | solver name |
| `metric` | TEXT | `HTM`, `QTM`, `STM` |
| `seed` | TEXT | string seed (hashed to 64 bits by the RNG) |
| `software_version` | TEXT | baked in at compile time |
| `environment` | TEXT | os, compiler, core count |
| `started_at` | TEXT | ISO-8601 UTC |
| `duration_seconds` | REAL | wall clock of the campaign |
| `status` | TEXT | `complete`, `partial`, ... |
| `config_json` | TEXT | full configuration |
| `result_json` | TEXT | aggregates, including the problem distribution |

Re-recording an existing experiment ID updates all non-key columns in place.
Previously recorded solves remain linked, in their original order, and continue
to appear in aggregates and exports. A new experiment must use a distinct ID;
an update does not clear a prior campaign's solves. Foreign-key enforcement
and the schema's explicit-delete cascade remain enabled. This requires no schema
migration and does not restore rows deleted by older versions.

### `solves`

One row per solver run: `experiment_id` (FK), `state_hex`, `state_facelets`,
`algorithm`, `metric`, `solution`, `solution_length`, `status`, `nodes_expanded`,
`nodes_generated`, `heuristic_evaluations`, `elapsed_seconds`, `verified`.

`verified` is 1 only when the sequence was re-applied to the start state inside the
producing process.

### `states`

A small registry of interesting states (`hex` PK, `facelets`, `source`, `added_at`),
used by regression tests and discovery runs.

### `schema_meta`

`key`/`value` pairs; `schema_version` is checked by `Database::schema_version()`.

## Versioning policy

* A change that only *adds* nullable columns or indices bumps the schema version and
  ships a migration in `data/schema/`.
* A change that removes or renames fields requires a new table and an export step;
  experiments are never silently reinterpreted.
* `Experiment::to_json`/`from_json` carry the same fields, so JSON exports remain
  readable even if the SQLite layout changes.

## Exports

```bash
abyss export --db runs.db --table experiments --format json --out experiments.json
abyss export --db runs.db --table solves --format csv --out solves.csv
```

Both formats export every row of the selected table, in the existing stable
order (experiments by descending start time and ID; solves by ascending
insertion ID). There is no silent 100,000-row cap. Export currently
materializes the selected records and payload in memory; very large exports
therefore require sufficient memory. A failed final write or close is an
error, not a successful export. The `--out` path cannot be the source
database or its WAL, shared-memory or rollback-journal sidecars, including
existing aliases through symlinks or hard links. Dangling output symlinks
are rejected. The command checks before
opening SQLite and before writing the export; this is not a filesystem
lock or protection against shell redirection. The bounded C++ retrieval defaults (100
experiments, 1,000 solves) are unchanged; pass `std::nullopt` explicitly
to request all rows.

CSV columns for solves: `experiment_id, algorithm, metric, status, solution_length,
nodes_expanded, nodes_generated, heuristic_evaluations, elapsed_seconds, verified,
state_hex, solution`. Values containing commas or quotes are quoted per RFC 4180.
