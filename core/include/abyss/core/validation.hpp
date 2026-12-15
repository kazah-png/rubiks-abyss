// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// State classification. Four distinct notions are kept apart deliberately:
//
//   Invalid          - not even a well-formed cube (broken permutation, bad range).
//   Unreachable      - a well-formed arrangement that no sequence of moves reaches
//                      (violates one of the three group constraints).
//   Reachable        - a legal cube position; every solver in this repository
//                      operates on this class.
//   Solved           - the identity element.
//
// Solvers additionally define which states they support via their public
// contract; Kociemba-style solvers in this repository support every reachable
// state, while bounded-depth searches may time out on some of them.

#pragma once

#include <string>
#include <vector>

#include "abyss/core/cubie.hpp"
#include "abyss/core/facelet.hpp"

namespace abyss::core {

enum class StateStatus { Invalid = 0, Unreachable = 1, Reachable = 2, Solved = 3 };

std::string to_string(StateStatus status);

struct ValidationReport {
    StateStatus status = StateStatus::Invalid;
    std::vector<std::string> issues;
    int corner_twist_sum = 0;
    int edge_flip_sum = 0;
    int corner_permutation_parity = 0;
    int edge_permutation_parity = 0;

    //! Well-formed as a cube, whether or not it is reachable.
    [[nodiscard]] bool valid() const noexcept { return status != StateStatus::Invalid; }
    [[nodiscard]] bool reachable() const noexcept {
        return status == StateStatus::Reachable || status == StateStatus::Solved;
    }
};

//! Full structural and group-theoretic analysis of a cubie state.
ValidationReport validate(const CubieCube& cube);

//! Convenience predicates built on validate().
bool is_valid(const CubieCube& cube);
bool is_reachable(const CubieCube& cube);

//! Validates a facelet cube by converting it to cubie form first.
ValidationReport validate(const FaceletCube& cube);

}  // namespace abyss::core
