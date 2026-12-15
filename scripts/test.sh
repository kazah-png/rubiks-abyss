#!/usr/bin/env bash
# Build and run the whole test suite. Usage: scripts/test.sh [preset]
set -euo pipefail
preset="${1:-debug}"
cmake --preset "$preset"
cmake --build --preset "$preset"
ctest --test-dir "build/$preset" --output-on-failure --timeout 2400
