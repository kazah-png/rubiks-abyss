#!/usr/bin/env bash
# Bundle the CLI, visual app and documentation. Usage: scripts/package.sh <build-dir> <version>
set -euo pipefail
build_dir="${1:-build/release}"
version="${2:-0.1.0}"
name="rubiks-abyss-$version"
mkdir -p dist staging
stage="staging/$name"
rm -rf "$stage"
mkdir -p "$stage/bin" "$stage/docs" "$stage/config" "$stage/prover"

for binary in apps/cli/abyss apps/cli/abyss.exe apps/visual/abyss-visual apps/visual/abyss-visual.exe; do
    if [ -f "$build_dir/$binary" ]; then
        cp "$build_dir/$binary" "$stage/bin/"
    fi
done
cp README.md LICENSE NOTICE "$stage/"
cp -r docs config "$stage/"
cp prover/lakefile.lean prover/lean-toolchain "$stage/prover/" || true
cp -r prover/Abyss "$stage/prover/" || true

tar -C staging -czf "dist/$name.tar.gz" "$name"
echo "wrote dist/$name.tar.gz"
