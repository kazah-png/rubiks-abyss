// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// Coordinates used by the two-phase algorithm.
//
// Phase 1 drives the cube into the subgroup G1 = <U, D, R2, L2, F2, B2>, i.e. a
// position in which every corner is untwisted, every edge is unflipped and the
// four middle-slice edges sit in the middle slice. It is described by three
// coordinates whose ranges multiply to 2187 * 2048 * 495.
//
// Phase 2 works inside G1, where only the permutations survive: 8! corner
// permutations, 8! permutations of the U/D edges and 4! permutations of the
// slice edges (24). Those are the coordinates the second search uses.
//
// Every coordinate below is defined by an explicit ranking so that the mapping
// cubie state <-> coordinate is a bijection, which is what makes the move tables
// and pruning tables exact rather than approximate.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "abyss/core/cubie.hpp"

namespace abyss::algorithms::kociemba {

inline constexpr std::size_t kTwistCount = 2187;        // 3^7
inline constexpr std::size_t kFlipCount = 2048;         // 2^11
inline constexpr std::size_t kSliceCount = 495;         // C(12,4)
inline constexpr std::size_t kCornerPermCount = 40320;  // 8!
inline constexpr std::size_t kEdgePermCount = 40320;    // 8!
inline constexpr std::size_t kSlicePermCount = 24;      // 4!

//! Binomial coefficient, evaluated at compile time.
constexpr std::uint32_t choose(int n, int k) noexcept {
    if (k < 0 || k > n) {
        return 0;
    }
    std::uint64_t result = 1;
    for (int i = 0; i < k; ++i) {
        result = result * static_cast<std::uint64_t>(n - i) / static_cast<std::uint64_t>(i + 1);
    }
    return static_cast<std::uint32_t>(result);
}

//! Factorials 0!..8!.
constexpr std::array<std::uint32_t, 9> kFactorial = {1, 1, 2, 6, 24, 120, 720, 5040, 40320};

//! Corner twist: base-3 digits of co[0..6]; co[7] is forced by the invariant.
std::uint16_t get_twist(const core::CubieCube& cube) noexcept;
void set_twist(core::CubieCube& cube, std::uint16_t twist) noexcept;

//! Edge flip: bits of eo[0..10]; eo[11] is forced by the invariant.
std::uint16_t get_flip(const core::CubieCube& cube) noexcept;
void set_flip(core::CubieCube& cube, std::uint16_t flip) noexcept;

//! Middle-slice coordinate: which four positions hold the slice edges.
//! Solved (slice edges on positions 8..11) ranks as 0.
std::uint16_t get_slice(const core::CubieCube& cube) noexcept;
void set_slice(core::CubieCube& cube, std::uint16_t slice) noexcept;

//! Lehmer rank of a permutation of [0, n).
template <std::size_t N>
std::uint32_t rank_permutation(const std::array<std::uint8_t, N>& permutation) noexcept {
    std::uint32_t rank = 0;
    for (std::size_t i = 0; i < N; ++i) {
        std::uint32_t smaller = 0;
        for (std::size_t j = i + 1; j < N; ++j) {
            if (permutation[j] < permutation[i]) {
                ++smaller;
            }
        }
        rank += smaller * kFactorial[N - 1 - i];
    }
    return rank;
}

//! Inverse of rank_permutation.
template <std::size_t N>
std::array<std::uint8_t, N> unrank_permutation(std::uint32_t rank) noexcept {
    std::array<std::uint8_t, N> permutation{};
    std::array<bool, N> used{};
    for (std::size_t i = 0; i < N; ++i) {
        const std::uint32_t block = kFactorial[N - 1 - i];
        std::uint32_t index = rank / block;
        rank %= block;
        std::size_t candidate = 0;
        for (std::size_t value = 0; value < N; ++value) {
            if (used[value]) {
                continue;
            }
            if (candidate == index) {
                permutation[i] = static_cast<std::uint8_t>(value);
                used[value] = true;
                break;
            }
            ++candidate;
        }
    }
    return permutation;
}

//! Corner permutation rank in [0, 40320).
std::uint16_t get_corner_perm(const core::CubieCube& cube) noexcept;
void set_corner_perm(core::CubieCube& cube, std::uint16_t rank) noexcept;

//! Permutation of the eight U/D edges across the eight U/D positions.
std::uint16_t get_edge_perm(const core::CubieCube& cube) noexcept;
void set_edge_perm(core::CubieCube& cube, std::uint16_t rank) noexcept;

//! Permutation of the four slice edges across the four slice positions.
std::uint8_t get_slice_perm(const core::CubieCube& cube) noexcept;
void set_slice_perm(core::CubieCube& cube, std::uint8_t rank) noexcept;

//! True when the state lies in the phase-1 goal set (a subgroup element).
bool in_phase2_subgroup(const core::CubieCube& cube) noexcept;

}  // namespace abyss::algorithms::kociemba
