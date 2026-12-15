// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors

#include "abyss/algorithms/uninformed.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <unordered_map>
#include <utility>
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

using Packed = std::array<std::uint8_t, 40>;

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

class BoundedDfs {
public:
    BoundedDfs(Solution& solution, Limits& limits) : solution_(solution), limits_(limits) {}

    bool run(const core::CubieCube& start, std::uint32_t depth) { return dfs(start, depth); }
    [[nodiscard]] const std::vector<core::Move>& path() const noexcept { return path_; }

private:
    bool dfs(const core::CubieCube& cube, std::uint32_t remaining) {
        if (limits_.exhausted()) {
            return false;
        }
        ++solution_.stats.nodes_expanded;
        solution_.stats.max_depth_reached = std::max<std::uint64_t>(solution_.stats.max_depth_reached, path_.size());
        if (cube.is_solved()) {
            return true;
        }
        if (remaining == 0) {
            return false;
        }
        for (const core::Move move : kOrderedMoves) {
            if (!path_.empty() && core::move_face(path_.back()) == core::move_face(move)) {
                continue;
            }
            ++solution_.stats.nodes_generated;
            path_.push_back(move);
            if (dfs(cube.applied(move), remaining - 1)) {
                return true;
            }
            path_.pop_back();
        }
        return false;
    }

    Solution& solution_;
    Limits& limits_;
    std::vector<core::Move> path_;
};

}  // namespace

SolveContract DepthFirstSolver::contract() const {
    SolveContract contract;
    contract.complete = false;
    contract.optimal = false;
    contract.metric = "HTM";
    contract.supported_states = "reachable";
    contract.limitations =
        "Bounded depth-first search: returns the first solution found inside the depth "
        "bound, which is usually far from optimal. Baseline only.";
    return contract;
}

Solution DepthFirstSolver::solve(const core::CubieCube& start, const SolveOptions& options) {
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
    BoundedDfs search(solution, limits);
    const std::uint32_t depth = std::min(depth_limit_, options.max_depth);
    if (search.run(start, depth)) {
        solution.moves = search.path();
        ++solution.stats.solutions_checked;
        solution.status =
            verify_solution(start, solution.moves) ? SolveStatus::Solved : SolveStatus::VerificationFailed;
        if (solution.status == SolveStatus::VerificationFailed) {
            solution.moves.clear();
        }
    } else {
        solution.status = limits.exhausted() ? limits.stop_status()
                                             : (depth == 0 ? SolveStatus::DepthLimit : SolveStatus::NoSolution);
    }
    solution.stats.elapsed_seconds = stopwatch.seconds();
    return solution;
}

SolveContract IterativeDeepeningSolver::contract() const {
    SolveContract contract;
    contract.complete = true;
    contract.optimal = true;
    contract.metric = "HTM";
    contract.supported_states = "reachable";
    contract.limitations = "Complete and optimal, but re-expands every iteration: practical only to depth ~8.";
    return contract;
}

Solution IterativeDeepeningSolver::solve(const core::CubieCube& start, const SolveOptions& options) {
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
    const std::uint32_t limit = std::min(depth_limit_, options.max_depth);
    for (std::uint32_t depth = 1; depth <= limit; ++depth) {
        BoundedDfs search(solution, limits);
        if (search.run(start, depth)) {
            solution.moves = search.path();
            ++solution.stats.solutions_checked;
            solution.status =
                verify_solution(start, solution.moves) ? SolveStatus::Solved : SolveStatus::VerificationFailed;
            if (solution.status == SolveStatus::VerificationFailed) {
                solution.moves.clear();
            }
            solution.stats.elapsed_seconds = stopwatch.seconds();
            return solution;
        }
        if (limits.exhausted()) {
            solution.status = limits.stop_status();
            solution.stats.elapsed_seconds = stopwatch.seconds();
            return solution;
        }
    }
    solution.status = SolveStatus::DepthLimit;
    solution.stats.elapsed_seconds = stopwatch.seconds();
    return solution;
}

SolveContract BidirectionalSolver::contract() const {
    SolveContract contract;
    contract.complete = true;
    contract.optimal = false;
    contract.metric = "HTM";
    contract.supported_states = "reachable";
    contract.limitations =
        "Expands both frontiers breadth-first, alternating the smaller frontier, and stops at the first "
        "connection, so the returned length can exceed the true distance by at most one move. Memory is "
        "shared by two hash tables; the state cap returns NodeLimit.";
    return contract;
}

Solution BidirectionalSolver::solve(const core::CubieCube& start, const SolveOptions& options) {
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
        bool has_parent;
    };
    struct Side {
        std::vector<Node> nodes;
        std::unordered_map<Packed, std::uint32_t, PackedHash> index;
        std::vector<std::uint32_t> frontier;
        std::size_t cursor = 0;
        std::uint32_t depth = 0;

        std::uint32_t insert(const Packed& state, std::uint32_t parent, core::Move move, bool has_parent) {
            const auto id = static_cast<std::uint32_t>(nodes.size());
            nodes.push_back({state, parent, static_cast<std::uint8_t>(move), has_parent});
            index.emplace(state, id);
            frontier.push_back(id);
            return id;
        }
    };

    Side forward;
    Side backward;
    forward.insert(start.bytes(), 0, core::Move::U, false);
    backward.insert(core::CubieCube::solved().bytes(), 0, core::Move::U, false);

    const auto reconstruct = [](const Side& side, std::uint32_t id) {
        std::vector<core::Move> moves;
        for (std::uint32_t walk = id; side.nodes[walk].has_parent; walk = side.nodes[walk].parent) {
            moves.push_back(static_cast<core::Move>(side.nodes[walk].move));
        }
        std::reverse(moves.begin(), moves.end());
        return moves;
    };

    std::uint32_t meeting_forward = 0;
    std::uint32_t meeting_backward = 0;
    bool met = false;

    while (!met) {
        if (limits.exhausted()) {
            solution.status = limits.stop_status();
            solution.stats.elapsed_seconds = stopwatch.seconds();
            return solution;
        }
        const Side& smaller =
            forward.frontier.size() - forward.cursor <= backward.frontier.size() - backward.cursor ? forward : backward;
        if (smaller.frontier.size() == smaller.cursor) {
            solution.status = SolveStatus::NoSolution;
            solution.stats.elapsed_seconds = stopwatch.seconds();
            return solution;
        }
        const bool expand_forward = &smaller == &forward;
        Side& side = expand_forward ? forward : backward;
        Side& other = expand_forward ? backward : forward;

        const std::size_t end = side.frontier.size();
        ++side.depth;
        for (; side.cursor < end; ++side.cursor) {
            const std::uint32_t id = side.frontier[side.cursor];
            const core::CubieCube cube = unpack(side.nodes[id].state);
            ++solution.stats.nodes_expanded;
            for (const core::Move move : kOrderedMoves) {
                if (!side.nodes[id].has_parent && false) {
                    continue;
                }
                ++solution.stats.nodes_generated;
                const Packed key = cube.applied(move).bytes();
                if (side.index.contains(key)) {
                    continue;
                }
                const std::uint32_t child = side.insert(key, id, move, true);
                const auto match = other.index.find(key);
                if (match != other.index.end()) {
                    meeting_forward = expand_forward ? child : match->second;
                    meeting_backward = expand_forward ? match->second : child;
                    met = true;
                    break;
                }
                if (side.nodes.size() >= config_.max_states_per_side) {
                    solution.status = SolveStatus::NodeLimit;
                    solution.stats.peak_memory_bytes =
                        static_cast<std::uint64_t>(forward.nodes.size() + backward.nodes.size()) * sizeof(Node);
                    solution.stats.elapsed_seconds = stopwatch.seconds();
                    return solution;
                }
            }
            if (met) {
                break;
            }
        }
        solution.stats.max_depth_reached = forward.depth + backward.depth;
    }

    std::vector<core::Move> moves = reconstruct(forward, meeting_forward);
    const auto tail = reconstruct(backward, meeting_backward);
    for (auto it = tail.rbegin(); it != tail.rend(); ++it) {
        moves.push_back(core::inverse(*it));
    }
    moves = core::MoveSequence(moves).simplified().moves();
    solution.moves = std::move(moves);
    ++solution.stats.solutions_checked;
    solution.stats.peak_memory_bytes =
        static_cast<std::uint64_t>(forward.nodes.size() + backward.nodes.size()) * sizeof(Node);
    solution.status = verify_solution(start, solution.moves) ? SolveStatus::Solved : SolveStatus::VerificationFailed;
    if (solution.status == SolveStatus::VerificationFailed) {
        solution.moves.clear();
    }
    solution.stats.elapsed_seconds = stopwatch.seconds();
    return solution;
}

}  // namespace abyss::algorithms
