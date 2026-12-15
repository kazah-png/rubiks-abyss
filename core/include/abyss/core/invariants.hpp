// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// Group-theoretic invariants of the 3x3x3 cube.
//
// The legal positions of the cube form the group (Z3^7 x Z2^11) |x (S8 x S12),
// modulo the three classical constraints:
//   1. sum of corner twists == 0 (mod 3)
//   2. sum of edge flips    == 0 (mod 2)
//   3. corner permutation parity == edge permutation parity
// Together they cut the naive 8!*3^8*12!*2^12 positions down to
// 8!*3^7*12!*2^11/2 = 43,252,003,274,489,856,000 reachable states.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace abyss::core {

//! Sum of the given twists modulo 3.
int twist_sum(const std::array<std::uint8_t, 8>& corner_orientation) noexcept;
//! Sum of the given flips modulo 2.
int flip_sum(const std::array<std::uint8_t, 12>& edge_orientation) noexcept;

//! 0 for even permutations, 1 for odd. Defined for any bijection of [0, n).
template <std::size_t N>
int permutation_parity(const std::array<std::uint8_t, N>& permutation) noexcept {
    std::array<bool, N> visited{};
    int transpositions = 0;
    for (std::size_t i = 0; i < N; ++i) {
        if (visited[i]) {
            continue;
        }
        std::size_t cycle_length = 0;
        std::size_t j = i;
        while (!visited[j]) {
            visited[j] = true;
            j = permutation[j];
            ++cycle_length;
        }
        if (cycle_length > 0) {
            transpositions += static_cast<int>(cycle_length) - 1;
        }
    }
    return transpositions % 2;
}

//! True if the array is a bijection of [0, N).
template <std::size_t N>
bool is_permutation(const std::array<std::uint8_t, N>& permutation) noexcept {
    std::array<bool, N> seen{};
    for (const std::uint8_t value : permutation) {
        if (value >= N || seen[value]) {
            return false;
        }
        seen[value] = true;
    }
    return true;
}

//! Number of reachable states, as an exact decimal string.
constexpr const char* kReachableStateCount = "43252003274489856000";

}  // namespace abyss::core
