// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// Heuristics: the projection codec must be a bijection, the databases must be
// admissible and consistent, and combinations must not break those properties.

#include <cstdint>
#include <memory>
#include <vector>

#include "abyss/algorithms/bfs.hpp"
#include "abyss/algorithms/heuristics.hpp"
#include "abyss/core/rng.hpp"
#include "abyss/core/scramble.hpp"
#include "abyss_test.hpp"

using namespace abyss::algorithms;
using namespace abyss::core;

namespace {

std::shared_ptr<const Heuristic> small_stack() {
    static std::shared_ptr<const Heuristic> stack = [] {
        auto corners = CubieSubsetDatabase::build(CubieSubsetDatabase::Family::Corners, 3);
        auto edges = CubieSubsetDatabase::build(CubieSubsetDatabase::Family::Edges, 3);
        return std::make_shared<MaxHeuristic>(
            std::vector<std::shared_ptr<const Heuristic>>{std::move(corners), std::move(edges)});
    }();
    return stack;
}

//! True optimal distance, computed by breadth-first search.
std::size_t optimal_distance(const CubieCube& state, std::uint32_t cap = 6) {
    BreadthFirstSolver solver{};
    const Solution solution = solver.solve(state, SolveOptions{.max_depth = cap});
    if (!solution.solved()) {
        return 99;
    }
    return solution.moves.size();
}

}  // namespace

ABYSS_TEST(heuristic_corner_codec_is_a_bijection) {
    for (std::uint32_t k = 1; k <= 4; ++k) {
        const auto database = CubieSubsetDatabase::build(CubieSubsetDatabase::Family::Corners, k);
        for (std::uint32_t index = 0; index < database->size(); ++index) {
            CubieCube cube;
            database->decode(index, cube);
            CHECK_EQ(database->encode(cube), index);
        }
        CHECK_NEAR(database->coverage(), 1.0, 1e-9);
    }
}

ABYSS_TEST(heuristic_edge_codec_is_a_bijection) {
    for (std::uint32_t k = 1; k <= 3; ++k) {
        const auto database = CubieSubsetDatabase::build(CubieSubsetDatabase::Family::Edges, k);
        for (std::uint32_t index = 0; index < database->size(); ++index) {
            CubieCube cube;
            database->decode(index, cube);
            CHECK_EQ(database->encode(cube), index);
        }
        CHECK_NEAR(database->coverage(), 1.0, 1e-9);
    }
}

ABYSS_TEST(heuristic_is_zero_on_the_solved_state) {
    const auto stack = small_stack();
    CHECK_EQ(stack->estimate(CubieCube::solved()), 0);
    CHECK_EQ(MisplacedCubiesHeuristic{}.estimate(CubieCube::solved()), 0);
    CHECK_EQ(OrientationHeuristic{}.estimate(CubieCube::solved()), 0);
}

ABYSS_TEST(heuristic_never_exceeds_the_true_distance) {
    const auto stack = small_stack();
    Random rng(4711);
    int checked = 0;
    for (int trial = 0; trial < 60; ++trial) {
        const CubieCube state = from_moves(random_move_scramble(rng, 1 + static_cast<std::size_t>(trial % 4)));
        const std::size_t optimal = optimal_distance(state);
        if (optimal > 6) {
            continue;
        }
        CHECK(stack->estimate(state) <= optimal);
        ++checked;
    }
    CHECK(checked > 50);
}

ABYSS_TEST(heuristic_is_consistent) {
    const auto stack = small_stack();
    Random rng(9001);
    for (int trial = 0; trial < 40; ++trial) {
        const CubieCube state = from_moves(random_move_scramble(rng, 8));
        const int base = stack->estimate(state);
        for (std::size_t m = 0; m < kMoveCount; ++m) {
            const int next = stack->estimate(state.applied(static_cast<Move>(m)));
            CHECK(base <= next + 1);
        }
    }
}

ABYSS_TEST(heuristic_combination_takes_component_maxima) {
    auto corners = CubieSubsetDatabase::build(CubieSubsetDatabase::Family::Corners, 3);
    auto edges = CubieSubsetDatabase::build(CubieSubsetDatabase::Family::Edges, 3);
    MaxHeuristic combined({corners, edges});
    Random rng(13);
    for (int trial = 0; trial < 40; ++trial) {
        const CubieCube state = from_moves(random_move_scramble(rng, 10));
        const int expected = std::max<int>(corners->estimate(state), edges->estimate(state));
        CHECK_EQ(combined.estimate(state), expected);
    }
    CHECK(combined.info().admissible);
    CHECK(combined.info().consistent);
    CHECK(combined.info().name.find("max(") == 0);
}

ABYSS_TEST(heuristic_caching_preserves_values) {
    auto inner = std::make_shared<MisplacedCubiesHeuristic>();
    CachedHeuristic cached(inner, 64);
    Random rng(17);
    for (int trial = 0; trial < 200; ++trial) {
        const CubieCube state = from_moves(random_move_scramble(rng, 6));
        CHECK_EQ(cached.estimate(state), inner->estimate(state));
        CHECK_EQ(cached.estimate(state), inner->estimate(state));  // second call hits the cache
    }
    CHECK(cached.hits() > 100);
    CHECK_EQ(cached.info().name.rfind("cached(", 0), static_cast<std::size_t>(0));
}

ABYSS_TEST(heuristic_describe_reports_metadata) {
    const auto database = CubieSubsetDatabase::build(CubieSubsetDatabase::Family::Corners, 3);
    const auto report = describe(*database);
    CHECK_EQ(report.string_at("name"), std::string("corner-pdb-3"));
    CHECK(report.bool_at("admissible"));
    CHECK(report.bool_at("consistent"));
    CHECK(report.int_at("max_value") > 0);
    CHECK(report.int_at("memory_bytes") > 0);
}

ABYSS_TEST(heuristic_orientation_baseline_is_documented_as_inconsistent) {
    const OrientationHeuristic orientation;
    CHECK(orientation.info().admissible);
    CHECK(!orientation.info().consistent);
    const CubieCube state = from_moves(*parse_move_sequence("R"));
    CHECK_EQ(orientation.estimate(state), 1);
}
