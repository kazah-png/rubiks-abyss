// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// Breadth-first search: complete and optimal, memory bounded by the size of the
// explored frontier. Practical to depth ~7 on the full cube; the depth-histogram
// helper is the tool that validates the move generator against the published
// position counts (OEIS A080601).

#pragma once

#include <cstdint>
#include <vector>

#include "abyss/algorithms/search.hpp"

namespace abyss::algorithms {

class BreadthFirstSolver final : public Solver {
public:
    struct Config {
        //! Hard cap on visited states; exceeding it returns NodeLimit.
        std::uint64_t max_visited = 5'000'000;
    };

    BreadthFirstSolver() = default;
    explicit BreadthFirstSolver(Config config) : config_(config) {}

    [[nodiscard]] std::string_view name() const noexcept override { return "bfs"; }
    [[nodiscard]] SolveContract contract() const override;
    Solution solve(const core::CubieCube& start, const SolveOptions& options) override;

private:
    Config config_;
};

//! Number of positions at each exact distance from the solved state.
struct LayerCounts {
    std::vector<std::uint64_t> layers;  //!< layers[d] = positions at distance d
    std::uint64_t visited = 0;
    double seconds = 0.0;
    bool truncated = false;  //!< true when the state cap stopped the expansion
};

//! Breadth-first enumeration of the move graph from the solved state.
//! Every state is stored in full, so the counts contain no hash collisions.
LayerCounts count_positions_by_depth(std::uint32_t max_depth, std::uint64_t max_states = 8'000'000);

}  // namespace abyss::algorithms
