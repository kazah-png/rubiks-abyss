// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// Scramble generation and uniform random-state sampling.

#pragma once

#include <cstddef>
#include <span>
#include <vector>

#include "abyss/core/cubie.hpp"
#include "abyss/core/rng.hpp"
#include "abyss/core/types.hpp"

namespace abyss::core {

//! A seeded volume of moves that is uniformly distributed over all positions.
//!
//! Uniformity argument: choose the corner permutation (8!), seven corner twists
//! (3^7), the edge permutation (12!) and eleven edge flips (2^11). Those four
//! choices determine a *valid* state bijectively (the last twist and the last
//! flip are forced by the invariants). If the two permutation parities differ,
//! swapping two edges yields an involution that maps the unreachable half onto
//! the reachable half, so the corrected draw is uniform over the 43 quintillion
//! reachable positions - not merely "a bunch of random moves".
CubieCube random_state(Random& rng) noexcept;

//! A random move sequence of the requested length that never repeats a face
//! consecutively (so it contains no trivially cancelling pairs).
std::vector<Move> random_move_scramble(Random& rng, std::size_t length);

//! True if the sequence never turns the same face twice in a row.
bool has_no_consecutive_face_repeat(std::span<const Move> moves) noexcept;

}  // namespace abyss::core
