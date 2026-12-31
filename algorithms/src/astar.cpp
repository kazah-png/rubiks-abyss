// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors

#include "abyss/algorithms/astar.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <queue>
#include <unordered_map>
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

struct QueueEntry {
    std::uint32_t cost = 0;
    std::uint32_t order = 0;
    std::uint32_t node = 0;

    //! Min-heap on (cost, insertion order) so ties are broken deterministically.
    friend bool operator>(const QueueEntry& a, const QueueEntry& b) {
        if (a.cost != b.cost) {
            return a.cost > b.cost;
        }
        return a.order > b.order;
    }
};

}  // namespace

SolveContract AStarSolver::contract() const {
    SolveContract contract;
    contract.complete = true;
    contract.optimal = true;
    contract.metric = "HTM";
    contract.supported_states = "reachable";
    contract.limitations =
        "Optimal for admissible heuristics, but stores every generated state: the open/closed sets dominate "
        "memory on the full cube. Practical to roughly 10 moves.";
    return contract;
}

Solution AStarSolver::solve(const core::CubieCube& start, const SolveOptions& options) {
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
        owned = std::make_shared<MisplacedCubiesHeuristic>();
        heuristic = owned.get();
    }

    struct Node {
        core::CubieCube cube;
        std::uint32_t parent;
        std::uint8_t move;
        bool has_parent;
    };
    std::vector<Node> nodes;
    nodes.push_back({start, 0, 0, false});
    // Hashes select buckets only; the complete state decides identity.
    std::unordered_map<core::CubieCube, std::uint32_t, core::CubieHash> best_cost;
    best_cost.emplace(start, 0);
    const auto estimate_memory = [&] {
        return static_cast<std::uint64_t>(nodes.size()) * sizeof(Node) +
               static_cast<std::uint64_t>(best_cost.size()) * (sizeof(decltype(best_cost)::value_type) + 16);
    };

    std::priority_queue<QueueEntry, std::vector<QueueEntry>, std::greater<>> open;
    open.push({heuristic->estimate(start), 0, 0});
    std::uint32_t order = 1;

    while (!open.empty()) {
        if (limits.exhausted()) {
            solution.status = limits.stop_status();
            solution.stats.elapsed_seconds = stopwatch.seconds();
            return solution;
        }
        const QueueEntry entry = open.top();
        open.pop();
        const Node current = nodes[entry.node];
        const auto known = best_cost.find(current.cube);
        if (known != best_cost.end() && known->second + heuristic->estimate(current.cube) < entry.cost) {
            continue;  // stale entry
        }
        ++solution.stats.nodes_expanded;
        ++solution.stats.heuristic_evaluations;
        if (current.cube.is_solved()) {
            std::vector<core::Move> path;
            for (std::uint32_t walk = entry.node; nodes[walk].has_parent; walk = nodes[walk].parent) {
                path.push_back(static_cast<core::Move>(nodes[walk].move));
            }
            std::reverse(path.begin(), path.end());
            solution.moves = std::move(path);
            ++solution.stats.solutions_checked;
            solution.status =
                verify_solution(start, solution.moves) ? SolveStatus::Solved : SolveStatus::VerificationFailed;
            if (solution.status == SolveStatus::VerificationFailed) {
                solution.moves.clear();
            }
            solution.stats.peak_memory_bytes = estimate_memory();
            solution.stats.elapsed_seconds = stopwatch.seconds();
            return solution;
        }
        if (nodes.size() >= config_.max_expansions) {
            solution.status = SolveStatus::NodeLimit;
            solution.stats.elapsed_seconds = stopwatch.seconds();
            return solution;
        }

        const std::uint32_t depth = entry.cost - heuristic->estimate(current.cube);
        if (depth >= options.max_depth) {
            continue;
        }
        for (const core::Move move : kOrderedMoves) {
            if (current.has_parent && core::move_face(static_cast<core::Move>(current.move)) == core::move_face(move)) {
                continue;
            }
            const core::CubieCube next = current.cube.applied(move);
            const std::uint32_t g = depth + 1;
            const auto found = best_cost.find(next);
            if (found != best_cost.end() && found->second <= g) {
                continue;
            }
            best_cost[next] = g;
            ++solution.stats.nodes_generated;
            const auto id = static_cast<std::uint32_t>(nodes.size());
            nodes.push_back({next, entry.node, static_cast<std::uint8_t>(move), true});
            open.push({g + heuristic->estimate(next), order++, id});
        }
    }

    solution.status = SolveStatus::NoSolution;
    solution.stats.peak_memory_bytes = estimate_memory();
    solution.stats.elapsed_seconds = stopwatch.seconds();
    return solution;
}

}  // namespace abyss::algorithms
