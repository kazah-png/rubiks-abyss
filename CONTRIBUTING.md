# Contributing

Thanks for considering a contribution. This project values **correctness and honesty
over volume**: a small well-tested change beats a large unverified one.

## Getting set up

```bash
cmake --preset debug && cmake --build --preset debug
ctest --test-dir build/debug --output-on-failure
```

See [docs/development/building.md](docs/development/building.md) for toolchain details.

## Ground rules

1. **Every claim needs evidence.** A change that claims optimality, completeness or a
   speed-up must come with a test or a reproducible benchmark in
   `benchmarks/reports/`.
2. **Never weaken a contract silently.** If you change a solver's guarantees, update
   `SolveContract`, the tests that assert it and the documentation in the same change.
3. **Solutions are verified.** Any new solver must re-apply its result before returning
   it (`verify_solution`). Tests that "usually" solve are not accepted.
4. **No copied code without attribution.** This project contains a clean-room engine; do
   not paste tables or algorithms from other solvers without a compatible license and a
   NOTICE entry.
5. **Keep the layering.** `core` must not depend on algorithms, data, UI or IO.

## Style

* C++23, 4-space indentation, `snake_case` functions, `PascalCase` types, 120 columns.
* `clang-format --style=file` is authoritative; CI checks it.
* Comments explain *why*, not *what*. Mathematical reasoning belongs in a comment or in
  `docs/`, and non-obvious constants must be justified.
* Lean: definitions first, theorems next, no `sorry` in the build.

## Tests

| Kind | Where | What it must show |
|---|---|---|
| unit | `core/tests`, `algorithms/tests` | behaviour of one component |
| property | same | invariants over many random cases |
| mathematical | `algorithms/tests/test_bfs.cpp` | agreement with published counts |
| integration | `tests/integration` | the CLI as a process, exit codes, JSON |
| visual | `apps/visual/tests` | deterministic pixels |

Add to the closest matching suite; new suites need a reason.

## Pull requests

* One logical change per pull request.
* Describe the experiment that supports any performance claim.
* Fill in the pull request template; the checklist mirrors the review criteria.
* CI must be green: build matrix, tests, formatting, sanitizers, Lean, Rust.

## Research proposals

Open an issue using the *research proposal* template. State the hypothesis, the
procedure that would decide it, the sample size, and how a negative result would be
recognised. Proposals that cannot be falsified are documentation ideas, not research.

## Commit messages

```
area: short imperative summary

Why the change is needed and what was measured. Reference issues.
```

## License

Contributions are accepted under Apache-2.0 (see [LICENSE](LICENSE)). By opening a pull
request you confirm you have the right to submit the code under that license.
