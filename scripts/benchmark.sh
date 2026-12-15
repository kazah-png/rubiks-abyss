#!/usr/bin/env bash
# Reproducible benchmark run. Usage: scripts/benchmark.sh <build-dir> [states] [seed]
set -euo pipefail
build_dir="${1:-build/release}"
states="${2:-25}"
seed="${3:-bench-1}"
cli="$build_dir/apps/cli/abyss"
if [ ! -x "$cli" ]; then
    cli="$cli.exe"
fi
mkdir -p benchmarks/reports
"$cli" benchmark --algorithms kociemba --states "$states" --seed "$seed" \
    --db benchmarks/reports/benchmark.db \
    --csv benchmarks/reports/benchmark.csv
"$cli" analyze --db benchmarks/reports/benchmark.db --json \
    > benchmarks/reports/summary.json
echo "wrote benchmarks/reports/benchmark.csv and summary.json"
