# Governance

## Model

Maintainer-led, contribution-friendly. The maintainers listed in
[AUTHORS.md](AUTHORS.md) have final say on design decisions; everyone is welcome to
propose, implement and review changes.

## Decision making

* Routine changes (bug fixes, tests, documentation, refactors) need one maintainer
  review.
* Changes to a mathematical contract (solver guarantees, coordinate definitions,
  serialisation formats) need a design note in `docs/design_decisions/` and two
  approvals.
* Changes to the public CLI or the database schema follow the same rule and must keep
  old data readable or provide a migration.

## Review criteria

1. Correctness: tests, invariants, and verification of returned solutions.
2. Honesty: documentation and `SolveContract` match the implementation.
3. Layering: no new dependencies from `core` to higher layers.
4. Performance: no unmeasured regressions on the benchmark suite.

## Becoming a maintainer

Sustained, high-quality contributions (code, reviews, experiments) over several months,
plus demonstrated care with correctness and documentation.
