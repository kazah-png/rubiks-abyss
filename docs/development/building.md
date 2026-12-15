# Building

## Requirements

| Tool | Version | Needed for |
|---|---|---|
| CMake | >= 3.28 | everything |
| Ninja (recommended) | any recent | build speed |
| C++ compiler | MSVC 19.38+, GCC 13+, Clang 17+, AppleClang 15+ | engine, apps |
| Rust | 1.75+ | `cluster/` |
| Lean 4 | v4.37.0 (via elan) | `prover/` |
| Python 3 | 3.9+ | documentation checks (CI only) |

SQLite is vendored (`third_party/sqlite`), so no package manager is required and the
build works offline.

## Presets

```bash
cmake --preset release && cmake --build --preset release
ctest --test-dir build/release --output-on-failure
```

Presets: `debug`, `release`, `reldeb`, `asan`, `ubsan`, `bench`.

## Plain CMake

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

## Options

| Option | Default | Meaning |
|---|---|---|
| `ABYSS_BUILD_TESTS` | ON | build the test binaries |
| `ABYSS_BUILD_BENCH` | ON | build the benchmark harness |
| `ABYSS_BUILD_VISUAL` | ON | build the graphical environment |
| `ABYSS_SANITIZE` | OFF | address (and undefined) sanitizers |
| `ABYSS_WERROR` | OFF | warnings as errors |
| `ABYSS_NATIVE_ARCH` | OFF | `-march=native` for local benchmarking |

## Windows notes

Run from a Developer Command Prompt, or call `vcvars64.bat` first. If neither `cmake`
nor `ninja` is installed system-wide, `pip install --user cmake ninja` provides both.

## Linux notes

Install `build-essential`, `cmake`, `ninja-build`. For sanitizer builds, clang is
recommended (`CC=clang CXX=clang++`).

## macOS notes

`brew install cmake ninja`; the default AppleClang toolchain works.

## Cluster and prover

```bash
cd cluster && cargo build --release && cargo test --release
cd prover && lake build
```

## Troubleshooting

| Symptom | Cause |
|---|---|
| `CMake can not determine linker language for target: abyss_sqlite` | C language not enabled; this project enables it via `project(... LANGUAGES C CXX)` |
| tests time out in Debug | the two-phase tables take seconds to build without optimisation; use Release |
| `lake build` says "no targets" | run it inside `prover/`, not the repository root |
