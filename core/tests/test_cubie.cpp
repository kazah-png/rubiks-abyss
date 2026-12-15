// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// Cubie-level algebra: move orders, inverses, composition, hashing, validity.

#include <array>
#include <cstdint>
#include <set>

#include "abyss/core/cubie.hpp"
#include "abyss/core/invariants.hpp"
#include "abyss/core/rng.hpp"
#include "abyss/core/scramble.hpp"
#include "abyss/core/validation.hpp"
#include "abyss_test.hpp"

using namespace abyss::core;

namespace {

CubieCube random_reachable(Random& rng) {
    return random_state(rng);
}

}  // namespace

ABYSS_TEST(cubie_solved_state_is_trivial) {
    const CubieCube cube = CubieCube::solved();
    CHECK(cube.is_solved());
    CHECK(is_permutation(cube.cp));
    CHECK(is_permutation(cube.ep));
    CHECK_EQ(twist_sum(cube.co), 0);
    CHECK_EQ(flip_sum(cube.eo), 0);
}

ABYSS_TEST(cubie_u_turn_cycles_corners_and_edges_without_twisting) {
    const CubieCube cube = CubieCube::solved().applied(Move::U);
    CHECK_EQ(cube.cp, (std::array<std::uint8_t, 8>{3, 0, 1, 2, 4, 5, 6, 7}));
    CHECK_EQ(cube.ep, (std::array<std::uint8_t, 12>{3, 0, 1, 2, 4, 5, 6, 7, 8, 9, 10, 11}));
    for (std::size_t i = 0; i < kCornerCount; ++i) {
        CHECK_EQ(cube.co[i], 0);
    }
    for (std::size_t i = 0; i < kEdgeCount; ++i) {
        CHECK_EQ(cube.eo[i], 0);
    }
}

ABYSS_TEST(cubie_r_turn_moves_urf_to_ubr_and_twists_it) {
    const CubieCube cube = CubieCube::solved().applied(Move::R);
    CHECK_EQ(cube.cp[3], 0);  // URF cubie now sits at UBR
    CHECK_EQ(cube.co[3], 1);  // and is twisted once
    CHECK_EQ(twist_sum(cube.co), 0);
    CHECK_EQ(flip_sum(cube.eo), 0);
}

ABYSS_TEST(cubie_every_quarter_turn_has_order_four) {
    for (std::size_t face = 0; face < kFaceCount; ++face) {
        const auto quarter = static_cast<Move>(face * 3);
        CubieCube cube = CubieCube::solved();
        for (int i = 0; i < 4; ++i) {
            cube.apply(quarter);
        }
        CHECK(cube.is_solved());
    }
}

ABYSS_TEST(cubie_inverse_undoes_every_move) {
    for (std::size_t m = 0; m < kMoveCount; ++m) {
        const auto move = static_cast<Move>(m);
        CubieCube cube = CubieCube::solved().applied(move);
        cube.apply(inverse(move));
        CHECK(cube.is_solved());
    }
}

ABYSS_TEST(cubie_state_inverse_round_trips) {
    Random rng(20260101);
    for (int trial = 0; trial < 200; ++trial) {
        const CubieCube state = random_reachable(rng);
        CHECK(compose(state, state.inverse()).is_solved());
        CHECK(compose(state.inverse(), state).is_solved());
    }
}

ABYSS_TEST(cubie_composition_is_associative) {
    Random rng(77);
    for (int trial = 0; trial < 100; ++trial) {
        const CubieCube a = random_reachable(rng);
        const CubieCube b = random_reachable(rng);
        const CubieCube c = random_reachable(rng);
        CHECK(compose(compose(a, b), c) == compose(a, compose(b, c)));
    }
}

ABYSS_TEST(cubie_applying_moves_matches_composition) {
    Random rng(4242);
    for (int trial = 0; trial < 50; ++trial) {
        const auto moves = random_move_scramble(rng, 12);
        const CubieCube stepwise = from_moves(moves);
        CubieCube accumulated = CubieCube::solved();
        for (const Move move : moves) {
            accumulated = compose(accumulated, CubieCube::solved().applied(move));
        }
        CHECK(stepwise == accumulated);
    }
}

ABYSS_TEST(cubie_power_and_conjugate_behave) {
    const CubieCube sexy = from_moves(*parse_move_sequence("R U R' U'"));
    const CubieCube six_times = power(sexy, 6);
    CHECK(!sexy.is_solved());
    // (R U R' U')^6 is the identity; the order divides 6.
    CHECK(six_times.is_solved());
    const CubieCube conjugated = conjugate(sexy, from_moves(*parse_move_sequence("F")));
    CHECK(!conjugated.is_solved());
    // Conjugation preserves order.
    CHECK(power(conjugated, 6).is_solved());
}

ABYSS_TEST(cubie_hash_discriminates_distinct_states) {
    Random rng(999);
    std::set<std::uint64_t> hashes;
    for (int trial = 0; trial < 2000; ++trial) {
        hashes.insert(random_reachable(rng).hash());
    }
    // A collision among 2000 random states in a 64-bit space would indicate a broken hash.
    CHECK_EQ(hashes.size(), static_cast<std::size_t>(2000));
}

ABYSS_TEST(cubie_validation_accepts_reachable_states) {
    Random rng(5150);
    for (int trial = 0; trial < 100; ++trial) {
        const CubieCube state = random_reachable(rng);
        const ValidationReport report = validate(state);
        CHECK(report.reachable());
        CHECK(report.valid());
        CHECK(report.issues.empty());
        CHECK_EQ(report.corner_twist_sum, 0);
        CHECK_EQ(report.edge_flip_sum, 0);
    }
}

ABYSS_TEST(cubie_solved_state_reports_solved) {
    CHECK(validate(CubieCube::solved()).status == StateStatus::Solved);
    CHECK(validate(CubieCube::solved().applied(Move::U)).status == StateStatus::Reachable);
}

ABYSS_TEST(cubie_validation_rejects_broken_permutations) {
    CubieCube broken = CubieCube::solved();
    broken.cp[1] = broken.cp[0];  // duplicate, no longer a bijection
    const ValidationReport report = validate(broken);
    CHECK(report.status == StateStatus::Invalid);
    CHECK(!report.reachable());
}

ABYSS_TEST(cubie_validation_rejects_twist_and_flip_violations) {
    CubieCube twisted = CubieCube::solved();
    twisted.co[0] = 1;
    CHECK(validate(twisted).status == StateStatus::Unreachable);

    CubieCube flipped = CubieCube::solved();
    flipped.eo[0] = 1;
    CHECK(validate(flipped).status == StateStatus::Unreachable);
}

ABYSS_TEST(cubie_validation_rejects_parity_violation) {
    CubieCube swapped = CubieCube::solved();
    std::swap(swapped.cp[0], swapped.cp[1]);
    const ValidationReport report = validate(swapped);
    CHECK(report.status == StateStatus::Unreachable);
    CHECK(report.corner_permutation_parity != report.edge_permutation_parity);
}
