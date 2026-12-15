# just is optional; the Makefile and CMake presets are the primary interfaces.
preset := "release"

default:
    @just --list

configure:
    cmake --preset {{preset}}

build: configure
    cmake --build --preset {{preset}}

test: build
    ctest --test-dir build/{{preset}} --output-on-failure

bench: build
    bash scripts/benchmark.sh build/{{preset}}

cluster:
    cd cluster && cargo build --release && cargo test --release

prover:
    cd prover && lake build

clean:
    rm -rf build dist
