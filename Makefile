# Convenience wrapper around CMake presets. `make help` lists the targets.
PRESET ?= release
BUILD_DIR ?= build/$(PRESET)
CMAKE ?= cmake

.PHONY: help configure build test bench cluster prover docs clean format

help:
	@echo "make configure   - configure the $(PRESET) preset"
	@echo "make build       - build the $(PRESET) preset"
	@echo "make test        - run the test suite"
	@echo "make bench       - run the reproducible benchmark (needs a CLI build)"
	@echo "make cluster     - build the Rust cluster components"
	@echo "make prover      - build the Lean 4 formalisation"
	@echo "make format      - format C++ sources in place"
	@echo "make clean       - remove build directories"

configure:
	$(CMAKE) --preset $(PRESET)

build: configure
	$(CMAKE) --build --preset $(PRESET)

test: build
	ctest --test-dir $(BUILD_DIR) --output-on-failure

bench: build
	bash scripts/benchmark.sh $(BUILD_DIR)

cluster:
	cd cluster && cargo build --release && cargo test --release

prover:
	cd prover && lake build

format:
	clang-format -i $$(find core algorithms data discovery apps tests -name '*.cpp' -o -name '*.hpp')

clean:
	rm -rf build dist
