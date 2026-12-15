# Benchmark datasets

Small, versioned problem sets used by the benchmark harness and the regression tests.

| File | Contents |
|---|---|
| `shallow-4.tsv` | 20 random-move scrambles of length 4, used to check optimality |
| `regression.tsv` | known-difficult states kept for regression testing |

Format: `id<TAB>scramble<TAB>notes`. Files are generated with a fixed seed so they can
be recreated exactly:

```bash
abyss scramble --length 4 --seed dataset-shallow --count 20
```

Do not edit these files by hand; regenerate them and record the seed in the header.
