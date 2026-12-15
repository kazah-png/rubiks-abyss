// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// Two-phase (Kociemba-style) solver.
//
// Phase 1 drives the position into the subgroup G1 = <U, D, R2, L2, F2, B2>.
// Phase 2 solves inside G1 with the ten subgroup-preserving moves.
//
// Guarantees: the solver is complete on every reachable state and returns a
// solution whose length is minimal *for the two-phase decomposition it searches*
// (the total length is scanned upwards, and every phase-1 endpoint reachable
// within the scanned budget is handed to phase 2). It is therefore near-optimal,
// not optimal: a shorter solution may exist that does not pass through G1 in a
// way this search examines. The distinction is deliberate and documented in
// docs/algorithms/kociemba.md.
//
// Every produced sequence is verified by re-applying it before it is returned.

#pragma once

#include <memory>
#include <string>

#include "abyss/algorithms/kociemba/tables.hpp"
#include "abyss/algorithms/search.hpp"

namespace abyss::algorithms {

class KociembaSolver final : public Solver {
public:
    struct Config {
        //! Upper bound on the total solution length that will be searched.
        std::uint32_t max_total_length = 24;
        //! Deepest phase-1 search that will be attempted.
        std::uint32_t max_phase1_depth = 12;
        //! Phase-1 endpoints examined per depth (bounds the worst case).
        std::uint32_t max_phase1_leaves = 20000;
        //! Depth budget handed to the first phase-2 attempt (solutions beyond it
        //! are still found by increasing the phase-1 depth).
        std::uint32_t phase2_initial_budget = 14;
        //! Optional directory for the on-disk table cache.
        std::string table_cache_dir;
        //! Simplifies the concatenated solution (merges same-face turns at the boundary).
        bool simplify = true;
    };

    KociembaSolver() = default;
    explicit KociembaSolver(Config config);
    ~KociembaSolver() override;

    [[nodiscard]] std::string_view name() const noexcept override { return "kociemba-two-phase"; }
    [[nodiscard]] SolveContract contract() const override;
    Solution solve(const core::CubieCube& start, const SolveOptions& options) override;

    //! The table set backing this solver (built lazily on first solve).
    [[nodiscard]] std::shared_ptr<const kociemba::Tables> tables() const;

private:
    Config config_;
    mutable std::shared_ptr<const kociemba::Tables> tables_;
};

}  // namespace abyss::algorithms
