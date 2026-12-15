#!/usr/bin/env bash
# Configure and build with a preset. Usage: scripts/build.sh [preset] [extra cmake args...]
set -euo pipefail
preset="${1:-release}"
shift || true
cmake --preset "$preset" "$@"
cmake --build --preset "$preset"
