// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors

#include "abyss/algorithms/ida_star.hpp"

#include <algorithm>
#include <vector>

#include "abyss/core/validation.hpp"

namespace abyss::algorithms {
namespace {

constexpr std::array<core::Move, core::kMoveCount> kOrderedMoves = {
    core::Move::U,
    core::Move::U2,
    core::Move::U3,
    core::Move::R,
    core::Move::R2,
    core::Move::R3,
    core::Move::F,
    core::Move::F2,
    core::Move::F3,
    core::Move::D,
    core::Move::D2,
    core::Move::D3,
    core::Move::L,
    core::Move::L2,
    core::Move::L3,
    core::Move::B,
    core::Move::B2,
    core::Move::B3,
};

class Search {
public:
    Search(const Heuristic& heuristic, Solution& solution, Limits& limits)
        : heuristic_(heuristic), solution_(solution), limits_(limits) {}

    bool run(const core::CubieCube& start, std::uint32_t bound) { return dfs(start, bound, 0); }

    [[nodiscard]] const std::vector<core::Move>& path() const noexcept { return path_; }

private:
    bool dfs(const core::CubieCube& cube, std::uint32_t remaining, std::uint32_t depth) {
        if (limits_.exhausted()) {
            return false;
        }
        ++solution_.stats.nodes_expanded;
        solution_.stats.max_depth_reached = std::max<std::uint64_t>(solution_.stats.max_depth_reached, depth);

        if (cube.is_solved()) {
            return true;
        }
        if (remaining == 0) {
            return false;
        }
        ++solution_.stats.heuristic_evaluations;
        const std::uint32_t estimate = heuristic_.estimate(cube);
        if (estimate > remaining) {
            return false;
        }

        const bool has_last = !path_.empty();
        const core::Face last_face = has_last ? core::move_face(path_.back()) : core::Face::U;
        for (const core::Move move : kOrderedMoves) {
            if (has_last && core::move_face(move) == last_face) {
                continue;
            }
            ++solution_.stats.nodes_generated;
            path_.push_back(move);
            const bool found = dfs(cube.applied(move), remaining - 1, depth + 1);
            if (found) {
                return true;
            }
            path_.pop_back();
        }
        return false;
    }

    const Heuristic& heuristic_;
    Solution& solution_;
    Limits& limits_;
    std::vector<core::Move> path_;
};

}  // namespace

SolveContract IDAStarSolver::contract() const {
    SolveContract contract;
    contract.complete = true;
    contract.optimal = true;
    contract.metric = "HTM";
    contract.supported_states = "reachable";
    contract.limitations =
        "Optimal given an admissible heuristic and an unlimited budget, but exponential in the distance: "
        "practical to roughly 10-12 HTM. Uninformed IDA* (heuristic == 0) is complete only up to the "
        "depth limit.";
    return contract;
}

Solution IDAStarSolver::solve(const core::CubieCube& start, const SolveOptions& options) {
    Solution solution;
    Stopwatch stopwatch;
    Limits limits(options, solution.stats);

    if (!core::is_reachable(start)) {
        solution.status = SolveStatus::Unreachable;
        solution.stats.elapsed_seconds = stopwatch.seconds();
        return solution;
    }
    if (start.is_solved()) {
        solution.status = SolveStatus::AlreadySolved;
        solution.stats.elapsed_seconds = stopwatch.seconds();
        return solution;
    }

    std::shared_ptr<const Heuristic> owned;
    const Heuristic* heuristic = heuristic_.get();
    if (heuristic == nullptr) {
        // Uninformed IDA*: the zero heuristic, which is trivially admissible.
        owned = std::make_shared<MisplacedCubiesHeuristic>();
        heuristic = owned.get();
    }
    solution.stats.peak_memory_bytes = heuristic->info().memory_bytes;

    const std::uint32_t limit = std::min<std::uint32_t>(depth_limit_, options.max_depth);
    const std::uint32_t lower = heuristic->estimate(start);
    for (std::uint32_t bound = std::max<std::uint32_t>(lower, 1); bound <= limit; ++bound) {
        Search search(*heuristic, solution, limits);
        if (search.run(start, bound)) {
            solution.moves = search.path();
            ++solution.stats.solutions_checked;
            if (!verify_solution(start, solution.moves)) {
                solution.moves.clear();
                solution.status = SolveStatus::VerificationFailed;
                solution.stats.elapsed_seconds = stopwatch.seconds();
                return solution;
            }
            solution.status = SolveStatus::Solved;
            solution.stats.elapsed_seconds = stopwatch.seconds();
            return solution;
        }
        if (limits.cancelled() || limits.node_limited() || limits.time_limited()) {
            solution.status = limits.stop_status();
            solution.stats.elapsed_seconds = stopwatch.seconds();
            return solution;
        }
    }
    solution.status = SolveStatus::DepthLimit;
    solution.stats.elapsed_seconds = stopwatch.seconds();
    return solution;
}

}  // namespace abyss::algorithms
