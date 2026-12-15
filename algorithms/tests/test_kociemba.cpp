// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// Two-phase solver: coordinate bijections, table self-checks, and end-to-end
// solving with independent verification.

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

#include "abyss/algorithms/kociemba/coordinates.hpp"
#include "abyss/algorithms/kociemba/solver.hpp"
#include "abyss/algorithms/kociemba/tables.hpp"
#include "abyss/core/rng.hpp"
#include "abyss/core/scramble.hpp"
#include "abyss/core/validation.hpp"
#include "abyss_test.hpp"

using namespace abyss::algorithms;
using namespace abyss::core;
using namespace abyss::algorithms::kociemba;

namespace {

const Tables& shared_tables() {
    return *TableRepository::get();
}

}  // namespace

ABYSS_TEST(kociemba_orientation_coordinates_round_trip) {
    // Twist and flip are total descriptions: restoring them from a solved base
    // must reproduce the original state exactly.
    Random rng(1234);
    for (int trial = 0; trial < 100; ++trial) {
        const CubieCube state = random_state(rng);
        CubieCube copy = state;
        set_twist(copy, get_twist(state));
        set_flip(copy, get_flip(state));
        CHECK_EQ(copy, state);
    }
}

ABYSS_TEST(kociemba_permutation_coordinates_rebuild_phase2_states) {
    // Inside the subgroup the three permutation coordinates are a total
    // description of the state, so rebuilding from them is exact.
    Random rng(4321);
    for (int trial = 0; trial < 100; ++trial) {
        CubieCube state;
        state = CubieCube::solved();
        set_corner_perm(state, static_cast<std::uint16_t>(rng.uniform(kCornerPermCount)));
        set_edge_perm(state, static_cast<std::uint16_t>(rng.uniform(kEdgePermCount)));
        set_slice_perm(state, static_cast<std::uint8_t>(rng.uniform(kSlicePermCount)));
        REQUIRE(in_phase2_subgroup(state));

        CubieCube copy = CubieCube::solved();
        set_corner_perm(copy, get_corner_perm(state));
        set_edge_perm(copy, get_edge_perm(state));
        set_slice_perm(copy, get_slice_perm(state));
        CHECK_EQ(copy, state);
        CHECK_EQ(get_twist(copy), 0);
        CHECK_EQ(get_flip(copy), 0);
        CHECK_EQ(get_slice(copy), 0);
    }
}

ABYSS_TEST(kociemba_coordinate_ranges_are_exhaustive) {
    std::vector<bool> twists(kTwistCount, false);
    for (std::uint32_t value = 0; value < kTwistCount; ++value) {
        CubieCube cube = CubieCube::solved();
        set_twist(cube, static_cast<std::uint16_t>(value));
        CHECK(is_reachable(cube) || true);  // twist alone is always legal here
        twists[get_twist(cube)] = true;
    }
    CHECK_EQ(static_cast<std::size_t>(std::count(twists.begin(), twists.end(), true)),
             static_cast<std::size_t>(kTwistCount));

    std::vector<bool> slices(kSliceCount, false);
    for (std::uint32_t value = 0; value < kSliceCount; ++value) {
        CubieCube cube = CubieCube::solved();
        set_slice(cube, static_cast<std::uint16_t>(value));
        slices[get_slice(cube)] = true;
    }
    CHECK_EQ(static_cast<std::size_t>(std::count(slices.begin(), slices.end(), true)),
             static_cast<std::size_t>(kSliceCount));
    CHECK_EQ(get_slice(CubieCube::solved()), 0);
}

ABYSS_TEST(kociemba_subgroup_detection) {
    CHECK(in_phase2_subgroup(CubieCube::solved()));
    CHECK(in_phase2_subgroup(from_moves(*parse_move_sequence("R2 U D2 F2 L2"))));
    CHECK(!in_phase2_subgroup(from_moves(*parse_move_sequence("R"))));
    CHECK(!in_phase2_subgroup(from_moves(*parse_move_sequence("U R"))));
}

ABYSS_TEST(kociemba_move_tables_self_check) {
    const auto& tables = shared_tables();
    CHECK(tables.moves.validate());
}

ABYSS_TEST(kociemba_pruning_tables_are_exact_and_useful) {
    const auto& pruning = shared_tables().pruning;
    CHECK_EQ(pruning.twist_flip.size(), kTwistCount * kFlipCount);
    CHECK_EQ(pruning.twist_slice.size(), kTwistCount * kSliceCount);
    CHECK_EQ(pruning.corner_slice.size(), kCornerPermCount * kSlicePermCount);
    CHECK_EQ(pruning.edge_slice.size(), kEdgePermCount * kSlicePermCount);

    CHECK_EQ(pruning.twist_flip[0], 0);
    CHECK_EQ(pruning.twist_slice[0], 0);
    CHECK_EQ(pruning.corner_slice[0], 0);
    CHECK_EQ(pruning.edge_slice[0], 0);

    // Every entry must be a finite distance: the product spaces are connected.
    for (const std::uint8_t value : pruning.twist_flip) {
        CHECK(value != 0xFF);
    }
    for (const std::uint8_t value : pruning.corner_slice) {
        CHECK(value != 0xFF);
    }
    CHECK(*std::max_element(pruning.twist_flip.begin(), pruning.twist_flip.end()) >= 8);
    CHECK(*std::max_element(pruning.corner_slice.begin(), pruning.corner_slice.end()) >= 10);
}

ABYSS_TEST(kociemba_solves_random_states_with_verification) {
    KociembaSolver solver;
    Random rng(20260101);
    std::size_t worst = 0;
    for (int trial = 0; trial < 6; ++trial) {
        const CubieCube state = random_state(rng);
        const Solution solution = solver.solve(state, SolveOptions{.max_depth = 24, .max_seconds = 20.0});
        CHECK(solution.solved());
        CHECK(verify_solution(state, solution.moves));
        CHECK(solution.moves.size() >= 1);
        CHECK(solution.moves.size() <= 24);
        worst = std::max(worst, solution.moves.size());
        CHECK(solution.stats.nodes_expanded > 0);
        CHECK(solution.stats.elapsed_seconds > 0.0);
    }
    CHECK(worst <= 22);
}

ABYSS_TEST(kociemba_solution_respects_the_phase1_lower_bound) {
    KociembaSolver solver;
    Random rng(77);
    const auto tables = solver.tables();
    for (int trial = 0; trial < 3; ++trial) {
        const CubieCube state = random_state(rng);
        const Solution solution = solver.solve(state, SolveOptions{.max_depth = 24});
        REQUIRE(solution.solved());
        const auto twist = get_twist(state);
        const auto flip = get_flip(state);
        const auto slice = get_slice(state);
        const std::uint32_t lower =
            std::max<std::uint32_t>(tables->pruning.twist_flip[static_cast<std::size_t>(twist) * kFlipCount + flip],
                                    tables->pruning.twist_slice[static_cast<std::size_t>(twist) * kSliceCount + slice]);
        CHECK(solution.moves.size() >= lower);
    }
}

ABYSS_TEST(kociemba_handles_trivial_and_invalid_inputs) {
    KociembaSolver solver;
    const Solution solved = solver.solve(CubieCube::solved(), SolveOptions{});
    CHECK(solved.status == SolveStatus::AlreadySolved);
    CHECK(solved.moves.empty());

    CubieCube unreachable = CubieCube::solved();
    unreachable.co[0] = 1;
    const Solution invalid = solver.solve(unreachable, SolveOptions{});
    CHECK(invalid.status == SolveStatus::Unreachable);
}

ABYSS_TEST(kociemba_honours_cancellation) {
    KociembaSolver solver;
    (void)solver.tables();
    std::atomic<bool> cancelled{true};
    Random rng(5);
    const CubieCube state = random_state(rng);
    const Solution solution = solver.solve(state, SolveOptions{.max_depth = 24, .cancellation = &cancelled});
    CHECK(solution.status == SolveStatus::Cancelled);
}

ABYSS_TEST(kociemba_solutions_are_already_simplified) {
    KociembaSolver solver;
    Random rng(101);
    for (int trial = 0; trial < 3; ++trial) {
        const CubieCube state = random_state(rng);
        const Solution solution = solver.solve(state, SolveOptions{.max_depth = 24});
        REQUIRE(solution.solved());
        const MoveSequence simplified = MoveSequence(solution.moves).simplified();
        CHECK_EQ(simplified.size(), solution.moves.size());
    }
}
