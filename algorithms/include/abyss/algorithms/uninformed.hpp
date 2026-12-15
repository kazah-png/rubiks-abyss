// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// Uninformed search baselines: bounded-depth DFS, iterative deepening DFS and
// bidirectional breadth-first search.
//
// They exist because claims about a heuristic search are only meaningful next to
// an uninformed reference on the *same* problem distribution. The benchmark
// harness always runs them on identical seeds.

#pragma once

#include <cstdint>
#include <string_view>

#include "abyss/algorithms/search.hpp"

namespace abyss::algorithms {

//! Plain depth-first search to a fixed depth: finds *a* solution, not a short one.
class DepthFirstSolver final : public Solver {
public:
    explicit DepthFirstSolver(std::uint32_t depth_limit = 10) : depth_limit_(depth_limit) {}

    [[nodiscard]] std::string_view name() const noexcept override { return "dfs"; }
    [[nodiscard]] SolveContract contract() const override;
    Solution solve(const core::CubieCube& start, const SolveOptions& options) override;

private:
    std::uint32_t depth_limit_;
};

//! Iterative deepening: complete and optimal, exponential in the depth.
class IterativeDeepeningSolver final : public Solver {
public:
    explicit IterativeDeepeningSolver(std::uint32_t depth_limit = 9) : depth_limit_(depth_limit) {}

    [[nodiscard]] std::string_view name() const noexcept override { return "iddfs"; }
    [[nodiscard]] SolveContract contract() const override;
    Solution solve(const core::CubieCube& start, const SolveOptions& options) override;

private:
    std::uint32_t depth_limit_;
};

//! Bidirectional breadth-first search: meets in the middle, halves the exponent.
class BidirectionalSolver final : public Solver {
public:
    struct Config {
        std::uint64_t max_states_per_side = 3'000'000;
    };

    BidirectionalSolver() = default;
    explicit BidirectionalSolver(Config config) : config_(config) {}

    [[nodiscard]] std::string_view name() const noexcept override { return "bidirectional-bfs"; }
    [[nodiscard]] SolveContract contract() const override;
    Solution solve(const core::CubieCube& start, const SolveOptions& options) override;

private:
    Config config_;
};

}  // namespace abyss::algorithms
