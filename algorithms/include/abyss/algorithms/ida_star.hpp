// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// IDA*: depth-first search with an admissible heuristic and iterative deepening.
//
// Complete and optimal under an admissible heuristic, with memory proportional to
// the depth. On the full cube the search tree is far too large to exhaust at the
// depth of real positions (diameter 20), so this solver is intended for shallow
// problems, for validating optimality claims on small depths, and as the
// reference implementation the two-phase solver is measured against.

#pragma once

#include <memory>
#include <string_view>

#include "abyss/algorithms/heuristics.hpp"
#include "abyss/algorithms/search.hpp"

namespace abyss::algorithms {

class IDAStarSolver final : public Solver {
public:
    explicit IDAStarSolver(std::shared_ptr<const Heuristic> heuristic = nullptr, std::uint32_t depth_limit = 12)
        : heuristic_(std::move(heuristic)), depth_limit_(depth_limit) {}

    [[nodiscard]] std::string_view name() const noexcept override { return "ida-star"; }
    [[nodiscard]] SolveContract contract() const override;
    Solution solve(const core::CubieCube& start, const SolveOptions& options) override;

private:
    std::shared_ptr<const Heuristic> heuristic_;
    std::uint32_t depth_limit_;
};

}  // namespace abyss::algorithms
