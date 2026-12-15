# Reproducibility notes

This directory records the exact commands behind the numbers quoted in the
documentation.

## Kociemba baseline (README performance table)

```bash
cmake --preset release && cmake --build --preset release
build/release/apps/cli/abyss benchmark --algorithm kociemba --states 100 \
    --seed bench-1 --db /tmp/kociemba-baseline.db --json > /tmp/kociemba-baseline.json
```

Reference machine: 12-core x86-64 desktop, MSVC 19.44, Release, single thread.
Observed: 100/100 verified, mean 20.04 HTM, median 20, max 22, mean 0.17 s.

## Position counts

```bash
ctest --test-dir build/release -R bfs --output-on-failure
```

The unit test asserts the layer sizes 1, 18, 243, 3240, 43239 (OEIS A080601) and
46,741 visited states up to depth 4. The discovery engine checks depth 5 through the
`layer-count-consistency` hypothesis.

## Formal proofs

```bash
cd prover && lake build
```

The build prints the axiom audit; only Lean's standard axioms appear.
