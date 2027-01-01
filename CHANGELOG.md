# Changelog

All notable changes to this project are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and the project adheres to
[Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Fixed

* Do not display a normalized facelet net for invalid raw cubie arrays.
  Structural reports retain the exact bytes and issues with null renderings;
  replay rejects malformed arrays before move arithmetic can normalize
  invalid orientation bytes into an apparently solved cube. Well-formed
  unreachable arrangements remain available for diagnosis.

* A*'s best-cost table and bounded heuristic cache retain the exact
  cubie state rather than treating a 64-bit hash as its identity.
  Zero-capacity memoisation now evaluates without storing; arbitrary
  eviction preserves the underlying heuristic's values. Three regressions
  exercise disabled and one-entry caches, 1,024 seeded move transitions
  and 144 shallow A* comparisons with breadth-first distances.

* Correct the standalone search baselines to the four-corner/four-edge
  support of each HTM turn. The old misplaced-count division by two
  overestimated even single-turn states. Both misplaced and orientation
  bounds are now the maximum of their separate ceiling-divided counts,
  with consistent metadata. Check all 46,741 states through depth four
  and their 841,338 outgoing moves, plus default IDA*/A* depth limits.


* CSV and JSON file exports now stage a complete checked write and close
  in a sibling temporary directory before publishing by rename. Reject
  final symlinks, special files and read-only outputs, preserve ordinary
  permission bits and retain prior bytes on staging failure. Verify
  destination metadata and source aliases again before publication.

* File exports reject destinations that identify the source database or
  its SQLite WAL, shared-memory and rollback-journal sidecars. Normalized
  paths and existing file identities are checked before opening SQLite
  and again before opening the destination, preventing accidental
  truncation through relative paths, symlinks and hard links.

* CSV and JSON export no longer silently stop at 100,000 rows. An explicit
  unbounded database retrieval retains the existing sorted order, while
  the default bounded query APIs stay unchanged. Failed final output writes
  or closes now return failure instead of reporting a successful export.

* Database analysis now includes per-algorithm median solution length and
  elapsed time in JSON and text, from the complete stored population rather
  than a limited retrieval. Independent numeric ranks handle odd/even groups,
  repeated values and separate algorithm labels without a schema migration.

* SQLite text reads now use the returned UTF-8 byte count rather than
  a C-string terminator. Embedded NULs no longer truncate stored metadata,
  identifiers or algorithm labels in retrieved records, aggregates and exports.

* Experiment updates now use an in-place SQLite upsert instead of replacing
  the parent row, which previously deleted its solves through the foreign-key
  cascade. Repeated metadata updates and resumed experiments preserve recorded
  results, aggregates and exports without a schema migration.

* Facelet conversion enforces the fixed URFDLB centre colours and unique
  corner/edge inventories. Balanced colour counts no longer allow swapped
  centres to masquerade as a solved cube or duplicate pieces to convert.
  Structurally valid but unreachable states retain their distinct status.

* Cubie JSON decoding rejects fractional and out-of-range numbers before
  converting to bytes, and validates present format and version fields without
  coercion. Unversioned documents and invalid but byte-representable states
  remain available for validation; malformed state files are rejected by the CLI.

* Discovery now checks the first return to the solved cube instead of testing
  only the fourth power of each quarter turn. JSON exposes the six measured
  orders.

## [0.1.0] - 2026-12-15

Initial development release.

### Added

* ABYSS-Core: geometry-derived move tables, cubie and facelet representations,
  validation against the three reachability constraints, canonical JSON/hex
  serialisation, deterministic RNG, uniform random-state sampling.
* ABYSS-Algorithms: BFS, DFS, iterative deepening, IDA*, A*, bidirectional search with
  explicit contracts, cooperative limits, cancellation and statistics.
* ABYSS-Heuristics: pattern databases over cubie subsets, max-combination with
  admissibility metadata, bounded caching.
* ABYSS-Kociemba: two-phase solver with derived move and pruning tables.
* ABYSS-Data: SQLite experiment store with a versioned schema, JSON/CSV export.
* ABYSS-Discovery: hypothesis catalogue, candidate generator, evidence classification.
* ABYSS-Prover: Lean 4 formalisation of the facelet permutation algebra plus an axiom
  audit.
* ABYSS-Cluster: coordinator and worker with a documented protocol, retries, timeouts
  and checkpointed results.
* ABYSS-Visual: software-rendered isometric cube, Win32 shell, solution playback.
* ABYSS-CLI: solve, scramble, validate, inspect, replay, benchmark, experiment,
  discover, analyze, export, version.
* CI: build matrix (Linux/GCC, Linux/Clang, Windows/MSVC, macOS), sanitizers,
  formatting, documentation checks, Lean and Rust jobs.

### Known limitations

* Two-phase solutions are near-optimal, not proven optimal.
* The visual environment renders an isometric projection only; no Vulkan backend.
* Formal verification covers the facelet algebra, not the cubie-level engine.
