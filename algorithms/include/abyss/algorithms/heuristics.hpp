// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// Heuristic subsystem.
//
// Every heuristic reports a lower bound on the number of *half turns* needed to
// reach the solved cube, together with an explicit admissibility/consistency
// claim. Three families are provided:
//
//   MisplacedCubies   each face turn affects at most four corner and four edge
//                     positions; max(ceil(c / 4), ceil(e / 4)) is a lower bound.
//   Orientation       apply the same bound to twisted corners and flipped edges.
//   CubieSubsetDatabase
//                     a pattern database over the projection onto a chosen set of
//                     cubies, built by breadth-first search over that projection.
//                     Exact distance inside the projection => admissible, and
//                     consistent because successors differ by at most one.
//
// Combinations use max(), never addition: two admissible heuristics that count
// overlapping moves cannot be summed without losing admissibility. That rule is
// enforced by the API (see MaxHeuristic).

#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "abyss/core/cubie.hpp"
#include "abyss/json.hpp"

namespace abyss::algorithms {

struct HeuristicInfo {
    std::string name;
    bool admissible = false;
    bool consistent = false;
    std::uint32_t max_value = 0;
    std::uint64_t memory_bytes = 0;
    std::string notes;
};

class Heuristic {
public:
    virtual ~Heuristic() = default;
    //! Lower bound on the HTM distance from `cube` to the solved state.
    [[nodiscard]] virtual std::uint8_t estimate(const core::CubieCube& cube) const = 0;
    [[nodiscard]] virtual const HeuristicInfo& info() const = 0;
};

//! max(ceil(misplaced corners / 4), ceil(misplaced edges / 4)).
class MisplacedCubiesHeuristic final : public Heuristic {
public:
    [[nodiscard]] std::uint8_t estimate(const core::CubieCube& cube) const override;
    [[nodiscard]] const HeuristicInfo& info() const override;
};

//! max(ceil(twisted corners / 4), ceil(flipped edges / 4)).
class OrientationHeuristic final : public Heuristic {
public:
    [[nodiscard]] std::uint8_t estimate(const core::CubieCube& cube) const override;
    [[nodiscard]] const HeuristicInfo& info() const override;
};

//! Pattern database of the projection onto a subset of corner or edge cubies.
class CubieSubsetDatabase final : public Heuristic {
public:
    enum class Family { Corners, Edges };

    //! Corners: 1..5 selected cubies. Edges: 1..5 selected cubies.
    //! The table size is P(8, k) * 3^k (corners) or P(12, k) * 2^k (edges).
    static std::shared_ptr<CubieSubsetDatabase> build(Family family, std::uint32_t subset_size);

    [[nodiscard]] std::uint8_t estimate(const core::CubieCube& cube) const override;
    [[nodiscard]] const HeuristicInfo& info() const override;

    [[nodiscard]] Family family() const noexcept { return family_; }
    [[nodiscard]] std::uint32_t subset_size() const noexcept { return subset_size_; }
    [[nodiscard]] const std::vector<std::uint8_t>& table() const noexcept { return table_; }
    //! Number of distinct abstract states covered by the table.
    [[nodiscard]] std::uint32_t size() const noexcept { return static_cast<std::uint32_t>(table_.size()); }
    //! Fraction of abstract states whose exact distance is known.
    [[nodiscard]] double coverage() const noexcept;

    //! Projection codec, exposed so tests can verify that it is a bijection.
    [[nodiscard]] std::uint32_t encode(const core::CubieCube& cube) const noexcept;
    void decode(std::uint32_t index, core::CubieCube& cube) const noexcept;

private:
    CubieSubsetDatabase(Family family, std::uint32_t subset_size, std::vector<std::uint8_t> table);
    void finalize_info();

    Family family_;
    std::uint32_t subset_size_ = 0;
    std::uint32_t state_count_ = 0;
    std::uint32_t position_block_ = 0;  //!< permutations factor
    std::uint32_t orientation_block_ = 0;
    std::vector<std::uint8_t> table_;
    HeuristicInfo info_;
};

//! Maximum of several admissible heuristics: admissible, and consistent when all parts are.
class MaxHeuristic final : public Heuristic {
public:
    explicit MaxHeuristic(std::vector<std::shared_ptr<const Heuristic>> parts);

    [[nodiscard]] std::uint8_t estimate(const core::CubieCube& cube) const override;
    [[nodiscard]] const HeuristicInfo& info() const override;
    [[nodiscard]] const std::vector<std::shared_ptr<const Heuristic>>& parts() const noexcept { return parts_; }

private:
    std::vector<std::shared_ptr<const Heuristic>> parts_;
    HeuristicInfo info_;
};

//! Memoises exact cube states in a bounded table; capacity zero disables storage.
class CachedHeuristic final : public Heuristic {
public:
    explicit CachedHeuristic(std::shared_ptr<const Heuristic> inner, std::size_t capacity = 1 << 20);

    [[nodiscard]] std::uint8_t estimate(const core::CubieCube& cube) const override;
    [[nodiscard]] const HeuristicInfo& info() const override;
    [[nodiscard]] std::uint64_t hits() const noexcept { return hits_; }
    [[nodiscard]] std::uint64_t misses() const noexcept { return misses_; }

private:
    std::shared_ptr<const Heuristic> inner_;
    std::size_t capacity_;
    mutable std::unordered_map<core::CubieCube, std::uint8_t, core::CubieHash> cache_;
    mutable std::uint64_t hits_ = 0;
    mutable std::uint64_t misses_ = 0;
    HeuristicInfo info_;
};

//! The default stack used by the CLI and benchmarks: corner and edge databases
//! combined with max(). Built lazily and shared between solvers.
std::shared_ptr<const Heuristic> default_heuristic(const std::string& table_cache_dir = {});

//! JSON description of a heuristic, for reports and experiment records.
json::Value describe(const Heuristic& heuristic);

}  // namespace abyss::algorithms
