// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// A* with an admissible heuristic. Complete and optimal for non-negative step
// costs, at the price of storing the open and closed sets. Included because the
// platform compares memory/time trade-offs between search families; on the full
// cube it is only practical for shallow problems.

#pragma once

#include <memory>
#include <string_view>

#include "abyss/algorithms/heuristics.hpp"
#include "abyss/algorithms/search.hpp"

namespace abyss::algorithms {

class AStarSolver final : public Solver {
public:
    struct Config {
        std::uint64_t max_expansions = 2'000'000;
    };

    AStarSolver() = default;
    explicit AStarSolver(std::shared_ptr<const Heuristic> heuristic, Config config)
        : heuristic_(std::move(heuristic)), config_(config) {}
    explicit AStarSolver(std::shared_ptr<const Heuristic> heuristic) : heuristic_(std::move(heuristic)) {}

    [[nodiscard]] std::string_view name() const noexcept override { return "astar"; }
    [[nodiscard]] SolveContract contract() const override;
    Solution solve(const core::CubieCube& start, const SolveOptions& options) override;

private:
    std::shared_ptr<const Heuristic> heuristic_;
    Config config_;
};

}  // namespace abyss::algorithms
