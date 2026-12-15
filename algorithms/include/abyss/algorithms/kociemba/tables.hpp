// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// Move and pruning tables for the two-phase algorithm.
//
// All tables are derived from the coordinate definitions in coordinates.hpp;
// nothing is transcribed from third-party sources. Two kinds of table exist:
//
//   Move tables      coordinate -> coordinate under each legal move of the phase.
//   Pruning tables   exact distance to the phase goal in the coordinate product,
//                    produced by breadth-first search over that product.
//
// The pruning tables are exact distances, hence admissible and consistent
// heuristics for the corresponding search.

#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "abyss/algorithms/kociemba/coordinates.hpp"
#include "abyss/core/cubie.hpp"
#include "abyss/core/types.hpp"

namespace abyss::algorithms::kociemba {

//! The ten moves that preserve the phase-1 subgroup, as indices into the 18-move set.
inline constexpr std::array<std::uint8_t, 10> kPhase2MoveIds = {0, 1, 2, 4, 7, 9, 10, 11, 13, 16};

//! Phase-2 move list as Move values (U U2 U3 R2 F2 D D2 D3 L2 B2).
inline constexpr std::array<core::Move, 10> kPhase2Moves = {
    core::Move::U,
    core::Move::U2,
    core::Move::U3,
    core::Move::R2,
    core::Move::F2,
    core::Move::D,
    core::Move::D2,
    core::Move::D3,
    core::Move::L2,
    core::Move::B2,
};

struct MoveTables {
    //! twist[m][coordinate] for all 18 face turns.
    std::array<std::array<std::uint16_t, kTwistCount>, core::kMoveCount> twist{};
    std::array<std::array<std::uint16_t, kFlipCount>, core::kMoveCount> flip{};
    std::array<std::array<std::uint16_t, kSliceCount>, core::kMoveCount> slice{};
    //! Phase-2 tables indexed by [phase2 step][coordinate].
    std::array<std::array<std::uint16_t, kCornerPermCount>, kPhase2Moves.size()> corner_perm{};
    std::array<std::array<std::uint16_t, kEdgePermCount>, kPhase2Moves.size()> edge_perm{};
    std::array<std::array<std::uint8_t, kSlicePermCount>, kPhase2Moves.size()> slice_perm{};

    //! True when [coordinate][move] agree with a direct computation (self-check).
    [[nodiscard]] bool validate() const;
};

struct PruningTables {
    std::vector<std::uint8_t> twist_flip;    //!< 2187 * 2048
    std::vector<std::uint8_t> twist_slice;   //!< 2187 * 495
    std::vector<std::uint8_t> corner_slice;  //!< 40320 * 24
    std::vector<std::uint8_t> edge_slice;    //!< 40320 * 24
};

struct Tables {
    MoveTables moves;
    PruningTables pruning;
    double build_seconds = 0.0;
    bool loaded_from_cache = false;

    [[nodiscard]] std::uint64_t memory_bytes() const noexcept;
};

//! Builds every table from scratch (single-threaded, deterministic). The table
//! set is ~9 MB, so it is filled in place rather than returned by value.
void build_tables(Tables& tables);

//! Builds only the coordinate move tables (used by tests and tooling).
void build_move_tables(MoveTables& tables);

//! Shared, immutable table set. Built once per process; optionally cached on disk.
class TableRepository {
public:
    //! Returns the process-wide tables. `cache_dir` (when non-empty) is used to
    //! load or store a binary cache keyed by the table format version.
    static std::shared_ptr<const Tables> get(const std::string& cache_dir = {});

    //! Table format identifier written into cache files.
    static constexpr std::uint32_t kCacheVersion = 3;
};

}  // namespace abyss::algorithms::kociemba
