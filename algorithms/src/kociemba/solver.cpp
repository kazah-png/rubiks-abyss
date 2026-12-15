// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors

#include "abyss/algorithms/kociemba/solver.hpp"

#include <algorithm>
#include <cstdint>
#include <vector>

#include "abyss/core/validation.hpp"

namespace abyss::algorithms {
namespace {

using kociemba::kSlicePermCount;
using kociemba::Tables;

//! Shared scratch space for the two searches. One vector holds the phase-1 prefix
//! followed by the phase-2 continuation.
class TwoPhaseSearch {
public:
    TwoPhaseSearch(const Tables& tables, Solution& solution, Limits& limits)
        : tables_(tables), solution_(solution), limits_(limits) {
        path_.reserve(32);
    }

    //! Enumerates phase-1 solutions of *exactly* `depth` moves; the visitor sees
    //! every subgroup endpoint together with its cubie state.
    template <typename Visitor>
    void enumerate_phase1(std::uint16_t twist,
                          std::uint16_t flip,
                          std::uint16_t slice,
                          std::uint32_t depth,
                          const core::CubieCube& cube,
                          Visitor&& visitor) {
        phase1_walk(twist, flip, slice, cube, depth, visitor);
    }

    //! Runs phase 2 on the current prefix with a hard depth bound.
    //!
    //! Iterative deepening over the phase-2 depth keeps the reported phase-2 part
    //! minimal for the chosen phase-1 endpoint, so the total length is as short as
    //! this decomposition allows.
    bool run_phase2(const core::CubieCube& cube, std::uint32_t budget) {
        const bool has_last = !path_.empty();
        const core::Face last_face = has_last ? core::move_face(path_.back()) : core::Face::U;
        const std::uint16_t corner = kociemba::get_corner_perm(cube);
        const std::uint16_t edge = kociemba::get_edge_perm(cube);
        const std::uint8_t slice = kociemba::get_slice_perm(cube);
        const std::uint32_t lower = heuristic_phase2(corner, edge, slice);
        for (std::uint32_t depth = lower; depth <= budget; ++depth) {
            if (phase2_recursive(corner, edge, slice, depth, last_face, has_last)) {
                return true;
            }
            if (aborted_) {
                return false;
            }
        }
        return false;
    }

    [[nodiscard]] std::uint32_t phase2_lower_bound(const core::CubieCube& cube) const {
        return heuristic_phase2(
            kociemba::get_corner_perm(cube), kociemba::get_edge_perm(cube), kociemba::get_slice_perm(cube));
    }

    [[nodiscard]] std::vector<core::Move> take_path() const { return path_; }
    void set_prefix(std::vector<core::Move> prefix) { path_ = std::move(prefix); }
    [[nodiscard]] const std::vector<core::Move>& path() const noexcept { return path_; }
    [[nodiscard]] bool aborted() const noexcept { return aborted_; }
    void set_leaf_limit(std::size_t limit) noexcept { leaf_limit_ = limit; }

    [[nodiscard]] std::uint32_t heuristic_phase1(std::uint16_t twist, std::uint16_t flip, std::uint16_t slice) const {
        const std::uint8_t twist_flip =
            tables_.pruning.twist_flip[static_cast<std::size_t>(twist) * kociemba::kFlipCount + flip];
        const std::uint8_t twist_slice =
            tables_.pruning.twist_slice[static_cast<std::size_t>(twist) * kociemba::kSliceCount + slice];
        return std::max<std::uint32_t>(twist_flip, twist_slice);
    }

    [[nodiscard]] std::uint32_t heuristic_phase2(std::uint16_t corner, std::uint16_t edge, std::uint8_t slice) const {
        const std::uint8_t corner_slice =
            tables_.pruning.corner_slice[static_cast<std::size_t>(corner) * kSlicePermCount + slice];
        const std::uint8_t edge_slice =
            tables_.pruning.edge_slice[static_cast<std::size_t>(edge) * kSlicePermCount + slice];
        return std::max<std::uint32_t>(corner_slice, edge_slice);
    }

private:
    template <typename Visitor>
    bool phase1_walk(std::uint16_t twist,
                     std::uint16_t flip,
                     std::uint16_t slice,
                     const core::CubieCube& cube,
                     std::uint32_t remaining,
                     Visitor& visitor) {
        if (limits_.exhausted()) {
            aborted_ = true;
            return false;
        }
        ++solution_.stats.nodes_expanded;

        if (remaining == 0) {
            if (twist != 0 || flip != 0 || slice != 0) {
                return true;
            }
            if (leaf_limit_ != 0 && leaves_visited_ >= leaf_limit_) {
                return false;  // cap reached: this depth is exhausted
            }
            ++leaves_visited_;
            return visitor(path_, cube);
        }
        if (heuristic_phase1(twist, flip, slice) > remaining) {
            return true;  // cannot reach the subgroup in time
        }

        const bool has_last = !path_.empty();
        const core::Face last_face = has_last ? core::move_face(path_.back()) : core::Face::U;
        for (std::size_t m = 0; m < core::kMoveCount; ++m) {
            const auto move = static_cast<core::Move>(m);
            if (has_last && core::move_face(move) == last_face) {
                continue;
            }
            const std::uint16_t next_twist = tables_.moves.twist[m][twist];
            const std::uint16_t next_flip = tables_.moves.flip[m][flip];
            const std::uint16_t next_slice = tables_.moves.slice[m][slice];
            if (heuristic_phase1(next_twist, next_flip, next_slice) > remaining - 1) {
                continue;
            }
            ++solution_.stats.nodes_generated;
            path_.push_back(move);
            const bool keep_going =
                phase1_walk(next_twist, next_flip, next_slice, cube.applied(move), remaining - 1, visitor);
            path_.pop_back();
            if (!keep_going) {
                return false;
            }
        }
        solution_.stats.max_depth_reached = std::max<std::uint64_t>(solution_.stats.max_depth_reached, path_.size());
        return true;
    }

    bool phase2_recursive(std::uint16_t corner,
                          std::uint16_t edge,
                          std::uint8_t slice,
                          std::uint32_t remaining,
                          core::Face last_face,
                          bool has_last) {
        if (limits_.exhausted()) {
            aborted_ = true;
            return false;
        }
        ++solution_.stats.nodes_expanded;
        if (remaining == 0) {
            return corner == 0 && edge == 0 && slice == 0;
        }
        if (heuristic_phase2(corner, edge, slice) > remaining) {
            return false;
        }
        for (std::size_t step = 0; step < kociemba::kPhase2Moves.size(); ++step) {
            const core::Move move = kociemba::kPhase2Moves[step];
            const core::Face face = core::move_face(move);
            if (has_last && face == last_face) {
                continue;
            }
            const std::uint16_t next_corner = tables_.moves.corner_perm[step][corner];
            const std::uint16_t next_edge = tables_.moves.edge_perm[step][edge];
            const std::uint8_t next_slice = tables_.moves.slice_perm[step][slice];
            if (heuristic_phase2(next_corner, next_edge, next_slice) > remaining - 1) {
                continue;
            }
            ++solution_.stats.nodes_generated;
            path_.push_back(move);
            if (phase2_recursive(next_corner, next_edge, next_slice, remaining - 1, face, true)) {
                return true;
            }
            path_.pop_back();
            if (aborted_) {
                return false;
            }
        }
        return false;
    }

    const Tables& tables_;
    Solution& solution_;
    Limits& limits_;
    std::vector<core::Move> path_;
    std::size_t leaves_visited_ = 0;
    std::size_t leaf_limit_ = 0;
    bool aborted_ = false;
};

}  // namespace

KociembaSolver::KociembaSolver(Config config) : config_(std::move(config)) {}

KociembaSolver::~KociembaSolver() = default;

std::shared_ptr<const kociemba::Tables> KociembaSolver::tables() const {
    if (!tables_) {
        tables_ = kociemba::TableRepository::get(config_.table_cache_dir);
    }
    return tables_;
}

SolveContract KociembaSolver::contract() const {
    SolveContract contract;
    contract.complete = true;
    contract.optimal = false;
    contract.metric = "HTM";
    contract.supported_states = "reachable";
    contract.limitations =
        "Two-phase decomposition: returned lengths are minimal within the scanned two-phase scheme, not "
        "provably optimal. Typical lengths are 19-22 HTM for random states. Phase-1 leaves per depth are "
        "capped (Config::max_phase1_leaves) so pathological inputs terminate; honour max_nodes and "
        "max_seconds when running batches.";
    return contract;
}

Solution KociembaSolver::solve(const core::CubieCube& start, const SolveOptions& options) {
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

    const auto tables = this->tables();
    solution.stats.peak_memory_bytes = tables->memory_bytes();

    const auto twist = static_cast<std::uint16_t>(kociemba::get_twist(start));
    const auto flip = static_cast<std::uint16_t>(kociemba::get_flip(start));
    const auto slice = static_cast<std::uint16_t>(kociemba::get_slice(start));

    const std::uint32_t max_total = std::min(config_.max_total_length, options.max_depth);

    TwoPhaseSearch search(*tables, solution, limits);
    search.set_leaf_limit(config_.max_phase1_leaves);

    std::vector<core::Move> best;
    std::uint32_t best_length = max_total + 1;
    const std::uint32_t lower = search.heuristic_phase1(twist, flip, slice);

    for (std::uint32_t d1 = lower; d1 <= config_.max_phase1_depth && d1 < best_length; ++d1) {
        struct Leaf {
            std::vector<core::Move> path;
            core::CubieCube endpoint;
            std::uint32_t phase2_lower = 0;
        };
        std::vector<Leaf> leaves;
        search.set_prefix({});
        search.enumerate_phase1(
            twist, flip, slice, d1, start, [&](const std::vector<core::Move>& path, const core::CubieCube& endpoint) {
                if (leaves.size() >= config_.max_phase1_leaves) {
                    return false;
                }
                leaves.push_back({path, endpoint, search.phase2_lower_bound(endpoint)});
                return true;
            });
        if (limits.cancelled() || limits.node_limited() || limits.time_limited() || search.aborted()) {
            break;
        }
        // Promising first: endpoints far from the subgroup are unlikely to finish
        // phase 2 inside the remaining budget.
        std::stable_sort(
            leaves.begin(), leaves.end(), [](const Leaf& a, const Leaf& b) { return a.phase2_lower < b.phase2_lower; });

        for (const Leaf& leaf : leaves) {
            if (limits.exhausted()) {
                break;
            }
            const std::uint32_t budget = best_length <= max_total
                                             ? best_length - 1 - d1
                                             : std::min(max_total - d1, config_.phase2_initial_budget);
            if (budget == 0 || leaf.phase2_lower > budget) {
                continue;
            }
            search.set_prefix(leaf.path);
            if (!search.run_phase2(leaf.endpoint, budget)) {
                continue;
            }
            std::vector<core::Move> candidate = search.take_path();
            if (config_.simplify) {
                candidate = core::MoveSequence(candidate).simplified().moves();
            }
            ++solution.stats.solutions_checked;
            if (!verify_solution(start, candidate)) {
                continue;  // a path that does not solve is never trusted
            }
            if (candidate.size() < best_length) {
                best_length = static_cast<std::uint32_t>(candidate.size());
                best = std::move(candidate);
            }
            if (d1 + 1 >= best_length) {
                break;
            }
        }
        if (!best.empty() && d1 + 1 >= best_length) {
            break;
        }
    }

    solution.stats.elapsed_seconds = stopwatch.seconds();
    if (!best.empty()) {
        solution.moves = std::move(best);
        solution.status = SolveStatus::Solved;
        return solution;
    }
    solution.status = limits.exhausted() ? limits.stop_status() : SolveStatus::DepthLimit;
    return solution;
}

}  // namespace abyss::algorithms
