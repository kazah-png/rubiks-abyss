// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// Search contracts shared by every solver in the platform.
//
// A solver must state its completeness and optimality claims explicitly; the
// platform never infers optimality from a fast answer. Every returned sequence
// is re-applied to the start state and checked before it leaves the library
// (see verify_solution), so a solver bug cannot silently produce a wrong plan.

#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "abyss/core/cubie.hpp"
#include "abyss/core/types.hpp"
#include "abyss/json.hpp"

namespace abyss::algorithms {

//! Why a search stopped.
enum class SolveStatus {
    AlreadySolved,       //!< The input was the solved cube; the solution is empty.
    Solved,              //!< A solution was found and verified.
    NoSolution,          //!< Search space exhausted (complete search only).
    DepthLimit,          //!< A depth bound prevented completion.
    NodeLimit,           //!< A node budget was exhausted.
    TimeLimit,           //!< A wall-clock budget was exhausted.
    Cancelled,           //!< The caller cancelled the search.
    Unreachable,         //!< The input state is not a legal cube position.
    VerificationFailed,  //!< The solver produced a sequence that does not solve the cube.
};

std::string_view to_string(SolveStatus status);

//! Search instrumentation. Counters are monotonic within one solve() call.
struct SearchStats {
    std::uint64_t nodes_expanded = 0;
    std::uint64_t nodes_generated = 0;
    std::uint64_t heuristic_evaluations = 0;
    std::uint64_t solutions_checked = 0;
    std::uint64_t peak_memory_bytes = 0;
    std::uint64_t max_depth_reached = 0;
    double elapsed_seconds = 0.0;

    abyss::json::Value to_json(core::Metric metric, std::size_t solution_length) const;
};

//! Cooperative limits. A zero value means "no limit".
struct SolveOptions {
    std::uint32_t max_depth = 20;
    std::uint64_t max_nodes = 0;
    double max_seconds = 0.0;
    const std::atomic<bool>* cancellation = nullptr;
};

//! What a solver promises. Populated by each implementation.
struct SolveContract {
    bool complete = false;
    bool optimal = false;
    std::string metric = "HTM";
    std::string supported_states = "reachable";
    std::string limitations;
};

//! Result of a single solve() call.
struct Solution {
    SolveStatus status = SolveStatus::NoSolution;
    std::vector<core::Move> moves;
    SearchStats stats;

    [[nodiscard]] bool solved() const noexcept {
        return status == SolveStatus::Solved || status == SolveStatus::AlreadySolved;
    }
    [[nodiscard]] std::string to_string() const;
    [[nodiscard]] std::size_t length(core::Metric metric) const noexcept;
};

//! Applies `moves` to `start` and reports whether the result is the solved cube.
bool verify_solution(const core::CubieCube& start, std::span<const core::Move> moves);

//! Base class for every search algorithm.
class Solver {
public:
    virtual ~Solver() = default;

    //! Stable identifier used in reports, databases and experiment configs.
    [[nodiscard]] virtual std::string_view name() const noexcept = 0;
    //! Honest description of the guarantees the implementation provides.
    [[nodiscard]] virtual SolveContract contract() const = 0;

    //! Solves `start`. Implementations must not exit the process or throw on
    //! limit exhaustion; they return the corresponding SolveStatus instead.
    virtual Solution solve(const core::CubieCube& start, const SolveOptions& options) = 0;
};

//! Wall-clock helper that keeps SearchStats::elapsed_seconds honest.
class Stopwatch {
public:
    Stopwatch() : start_(std::chrono::steady_clock::now()) {}
    [[nodiscard]] double seconds() const {
        const auto delta = std::chrono::steady_clock::now() - start_;
        return std::chrono::duration<double>(delta).count();
    }

private:
    std::chrono::steady_clock::time_point start_;
};

//! Shared limit bookkeeping used by the recursive searches.
class Limits {
public:
    Limits(const SolveOptions& options, SearchStats& stats) : options_(options), stats_(stats) {}

    //! Returns true when the search must stop.
    [[nodiscard]] bool exhausted() {
        if (options_.cancellation != nullptr && options_.cancellation->load(std::memory_order_relaxed)) {
            cancelled_ = true;
            return true;
        }
        if (options_.max_nodes != 0 && stats_.nodes_expanded >= options_.max_nodes) {
            node_limited_ = true;
            return true;
        }
        if (options_.max_seconds > 0.0 && stats_.nodes_expanded % 4096 == 0 &&
            stopwatch_.seconds() > options_.max_seconds) {
            time_limited_ = true;
            return true;
        }
        return false;
    }

    [[nodiscard]] bool cancelled() const noexcept { return cancelled_; }
    [[nodiscard]] bool node_limited() const noexcept { return node_limited_; }
    [[nodiscard]] bool time_limited() const noexcept { return time_limited_; }
    [[nodiscard]] SolveStatus stop_status() const noexcept {
        if (cancelled_)
            return SolveStatus::Cancelled;
        if (time_limited_)
            return SolveStatus::TimeLimit;
        return SolveStatus::NodeLimit;
    }

private:
    const SolveOptions& options_;
    SearchStats& stats_;
    Stopwatch stopwatch_{};
    bool cancelled_ = false;
    bool node_limited_ = false;
    bool time_limited_ = false;
};

}  // namespace abyss::algorithms
