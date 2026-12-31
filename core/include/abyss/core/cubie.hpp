// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// Cubie-level cube state. This is the primary computational representation:
// 40 bytes, trivially copyable, no heap allocation, cheap to hash and copy.
//
// Permutation convention: cp[position] = cubie occupying that position, where
// positions follow the canonical order URF UFL ULB UBR DFR DLF DBL DRB and
// edges UR UF UL UB DR DF DL DB FR FL BL BR. Orientation values are 0,1,2
// (corners) and 0,1 (edges); see docs/mathematical_foundations/conventions.md.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include "abyss/core/types.hpp"

namespace abyss::core {

struct CubieCube {
    std::array<std::uint8_t, kCornerCount> cp{};  //!< corner permutation
    std::array<std::uint8_t, kCornerCount> co{};  //!< corner orientation
    std::array<std::uint8_t, kEdgeCount> ep{};    //!< edge permutation
    std::array<std::uint8_t, kEdgeCount> eo{};    //!< edge orientation

    //! The solved cube.
    static constexpr CubieCube solved() noexcept {
        CubieCube cube{};
        for (std::size_t i = 0; i < kCornerCount; ++i) {
            cube.cp[i] = static_cast<std::uint8_t>(i);
        }
        for (std::size_t i = 0; i < kEdgeCount; ++i) {
            cube.ep[i] = static_cast<std::uint8_t>(i);
        }
        return cube;
    }

    [[nodiscard]] bool is_solved() const noexcept { return *this == solved(); }

    //! Applies one face turn in place.
    void apply(Move move) noexcept;
    //! Returns the state after one face turn.
    [[nodiscard]] CubieCube applied(Move move) const noexcept;

    void apply(std::span<const Move> moves) noexcept;
    [[nodiscard]] CubieCube applied(std::span<const Move> moves) const noexcept;

    //! Group inverse: the cube that undoes this one.
    [[nodiscard]] CubieCube inverse() const noexcept;

    //! 64-bit hash for indexing states, not a unique state identity.
    [[nodiscard]] std::uint64_t hash() const noexcept;

    //! Canonical byte layout (40 bytes: cp, co, ep, eo), for hashing and compact IO.
    [[nodiscard]] std::array<std::uint8_t, 40> bytes() const noexcept;

    friend bool operator==(const CubieCube&, const CubieCube&) = default;
};

//! Hasher for tables keyed by the complete CubieCube (operator==).
struct CubieHash {
    [[nodiscard]] std::size_t operator()(const CubieCube& cube) const noexcept {
        const auto value = cube.hash();
        return static_cast<std::size_t>(value ^ (value >> 32));
    }
};

//! Group multiplication: the element obtained by applying `a` and then `b`.
[[nodiscard]] CubieCube compose(const CubieCube& a, const CubieCube& b) noexcept;
[[nodiscard]] CubieCube operator*(const CubieCube& a, const CubieCube& b) noexcept;
//! Group exponent: e.g. power(U, 4) == solved.
[[nodiscard]] CubieCube power(const CubieCube& cube, int exponent) noexcept;
//! Conjugation b * a * b^-1.
[[nodiscard]] CubieCube conjugate(const CubieCube& a, const CubieCube& b) noexcept;

//! The cube obtained by applying the given moves to the solved cube.
[[nodiscard]] CubieCube from_moves(std::span<const Move> moves) noexcept;

//! Coypright-free, geometry-derived move tables for the 18 face turns.
struct CubieMoveTables {
    std::array<std::array<std::uint8_t, kCornerCount>, kMoveCount> corner_perm{};
    std::array<std::array<std::uint8_t, kCornerCount>, kMoveCount> corner_ori{};
    std::array<std::array<std::uint8_t, kEdgeCount>, kMoveCount> edge_perm{};
    std::array<std::array<std::uint8_t, kEdgeCount>, kMoveCount> edge_ori{};

    //! Derived from the sticker geometry on first use.
    static const CubieMoveTables& instance() noexcept;
};

}  // namespace abyss::core
