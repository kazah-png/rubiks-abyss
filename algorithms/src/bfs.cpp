// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors

#include "abyss/algorithms/bfs.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <unordered_map>
#include <utility>
#include <vector>

#include "abyss/core/validation.hpp"

namespace abyss::algorithms {
namespace {

using Packed = std::array<std::uint8_t, 40>;

struct PackedHash {
    std::size_t operator()(const Packed& key) const noexcept {
        std::uint64_t h = 0xCBF29CE484222325ULL;
        for (const std::uint8_t byte : key) {
            h ^= byte;
            h *= 0x100000001B3ULL;
        }
        return static_cast<std::size_t>(h ^ (h >> 32));
    }
};

//! Fixed move order keeps BFS (and therefore reported solutions) deterministic.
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

core::CubieCube unpack(const Packed& packed) {
    core::CubieCube cube;
    for (std::size_t i = 0; i < core::kCornerCount; ++i) {
        cube.cp[i] = packed[i];
        cube.co[i] = packed[8 + i];
    }
    for (std::size_t i = 0; i < core::kEdgeCount; ++i) {
        cube.ep[i] = packed[16 + i];
        cube.eo[i] = packed[28 + i];
    }
    return cube;
}

}  // namespace

SolveContract BreadthFirstSolver::contract() const {
    SolveContract contract;
    contract.complete = true;
    contract.optimal = true;
    contract.metric = "HTM";
    contract.supported_states = "reachable";
    contract.limitations =
        "Stores every visited state; practical only for shallow scrambles (depth <= 7). "
        "Returns NodeLimit when Config::max_visited is exhausted.";
    return contract;
}

Solution BreadthFirstSolver::solve(const core::CubieCube& start, const SolveOptions& options) {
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

    struct Node {
        Packed state;
        std::uint32_t parent;
        std::uint8_t move;
    };

    std::vector<Node> nodes;
    nodes.reserve(1 << 16);
    nodes.push_back({start.bytes(), 0, 0});
    std::unordered_map<Packed, std::uint32_t, PackedHash> visited;
    visited.reserve(1 << 16);
    visited.emplace(nodes.front().state, std::uint32_t{0});

    std::vector<std::uint32_t> frontier{0};
    std::size_t frontier_begin = 0;
    std::uint32_t depth = 0;

    const auto finish = [&](SolveStatus status) {
        solution.status = status;
        solution.stats.peak_memory_bytes = static_cast<std::uint64_t>(nodes.size()) * sizeof(Node) +
                                           static_cast<std::uint64_t>(visited.size()) * (sizeof(Packed) + 40);
        solution.stats.elapsed_seconds = stopwatch.seconds();
    };

    while (frontier_begin < frontier.size()) {
        if (depth >= options.max_depth) {
            finish(SolveStatus::DepthLimit);
            return solution;
        }
        ++depth;
        solution.stats.max_depth_reached = depth;
        const std::size_t frontier_end = frontier.size();

        for (std::size_t cursor = frontier_begin; cursor < frontier_end; ++cursor) {
            if (limits.exhausted()) {
                finish(limits.stop_status());
                return solution;
            }
            const std::uint32_t index = frontier[cursor];
            const core::CubieCube cube = unpack(nodes[index].state);
            ++solution.stats.nodes_expanded;

            const bool has_previous = index != 0;
            const core::Face previous_face =
                has_previous ? core::move_face(static_cast<core::Move>(nodes[index].move)) : core::Face::U;

            for (const core::Move move : kOrderedMoves) {
                if (has_previous && core::move_face(move) == previous_face) {
                    continue;  // turning the same face twice in a row never helps
                }
                ++solution.stats.nodes_generated;
                const core::CubieCube next = cube.applied(move);
                Packed key = next.bytes();
                if (visited.contains(key)) {
                    continue;
                }
                if (nodes.size() >= std::min<std::uint64_t>(config_.max_visited, 0xFFFFFFFEULL)) {
                    finish(SolveStatus::NodeLimit);
                    return solution;
                }
                const auto id = static_cast<std::uint32_t>(nodes.size());
                visited.emplace(key, id);
                nodes.push_back(Node{key, index, static_cast<std::uint8_t>(move)});
                frontier.push_back(id);

                if (next.is_solved()) {
                    std::vector<core::Move> path;
                    for (std::uint32_t walk = id; walk != 0; walk = nodes[walk].parent) {
                        path.push_back(static_cast<core::Move>(nodes[walk].move));
                    }
                    std::reverse(path.begin(), path.end());
                    solution.moves = std::move(path);
                    ++solution.stats.solutions_checked;
                    const bool verified = verify_solution(start, solution.moves);
                    if (!verified) {
                        solution.moves.clear();
                        finish(SolveStatus::VerificationFailed);
                    } else {
                        finish(SolveStatus::Solved);
                    }
                    return solution;
                }
            }
        }
        frontier_begin = frontier_end;
    }

    finish(SolveStatus::NoSolution);
    return solution;
}

LayerCounts count_positions_by_depth(std::uint32_t max_depth, std::uint64_t max_states) {
    LayerCounts result;
    Stopwatch stopwatch;
    result.layers.assign(static_cast<std::size_t>(max_depth) + 1, 0);

    std::unordered_map<Packed, std::uint16_t, PackedHash> visited;
    visited.reserve(1 << 20);
    std::vector<Packed> frontier;
    frontier.push_back(core::CubieCube::solved().bytes());
    visited.emplace(frontier.front(), std::uint16_t{0});
    result.layers[0] = 1;

    for (std::uint32_t depth = 1; depth <= max_depth; ++depth) {
        std::vector<Packed> next_frontier;
        next_frontier.reserve(frontier.size() * 8);
        for (const Packed& packed : frontier) {
            const core::CubieCube cube = unpack(packed);
            for (const core::Move move : kOrderedMoves) {
                const Packed key = cube.applied(move).bytes();
                if (visited.contains(key)) {
                    continue;
                }
                if (visited.size() >= max_states) {
                    result.truncated = true;
                    result.layers[depth] = next_frontier.size();
                    result.visited = visited.size();
                    result.seconds = stopwatch.seconds();
                    return result;
                }
                visited.emplace(key, static_cast<std::uint16_t>(depth));
                next_frontier.push_back(key);
            }
        }
        result.layers[depth] = next_frontier.size();
        frontier = std::move(next_frontier);
        if (frontier.empty()) {
            break;
        }
    }

    result.visited = visited.size();
    result.seconds = stopwatch.seconds();
    return result;
}

}  // namespace abyss::algorithms
