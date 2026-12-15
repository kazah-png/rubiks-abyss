## Summary

<!-- What changes, and why. -->

## Kind of change

- [ ] bug fix
- [ ] new feature
- [ ] algorithm or mathematical change
- [ ] performance improvement (attach the benchmark)
- [ ] documentation only
- [ ] build / CI

## Checklist

- [ ] `cmake --build --preset release` succeeds
- [ ] `ctest --test-dir build/release --output-on-failure` passes
- [ ] new behaviour is covered by tests
- [ ] solver changes still verify their output (`verify_solution` is enforced)
- [ ] `SolveContract` and documentation updated if guarantees changed
- [ ] no copied code without attribution in `NOTICE`
- [ ] `core` still has no dependency on higher layers
- [ ] formatting is clean (`clang-format --style=file`)

## Evidence

<!-- For performance or correctness claims: the command, the numbers, the seed. -->
