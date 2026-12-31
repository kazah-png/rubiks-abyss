// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// Heuristics: the projection codec must be a bijection, the databases must be
// admissible and consistent, and combinations must not break those properties.

#include <array>
#include <cstdint>
#include <memory>
#include <set>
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

ABYSS_TEST(heuristic_zero_capacity_is_uncached) {
    auto inner = std::make_shared<MisplacedCubiesHeuristic>();
    CachedHeuristic cached(inner, 0);
    const auto state = from_moves(*parse_move_sequence("R U F"));
    for (int i = 0; i < 10; ++i) {
        CHECK_EQ(cached.estimate(state), inner->estimate(state));
    }
    CHECK_EQ(cached.hits(), 0U);
    CHECK_EQ(cached.misses(), 10U);
}

ABYSS_TEST(heuristic_single_entry_eviction_retains_exact_values) {
    const auto inner = small_stack();
    Random rng(2001);
    auto previous = CubieCube::solved();
    for (int i = 0; i < 1024; ++i) {
        // Every face turn changes the complete cube. Repeating the new
        // state is a hit; returning to the evicted state is a miss.
        const auto next = previous.applied(static_cast<Move>(rng.uniform(18)));
        CHECK(next != previous);
        CachedHeuristic cached(inner, 1);
        CHECK_EQ(cached.estimate(next), inner->estimate(next));
        CHECK_EQ(cached.estimate(next), inner->estimate(next));
        CHECK_EQ(cached.estimate(previous), inner->estimate(previous));
        CHECK_EQ(cached.estimate(next), inner->estimate(next));
        CHECK_EQ(cached.hits(), 1U);
        CHECK_EQ(cached.misses(), 3U);
        previous = next;
    }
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

ABYSS_TEST(heuristic_face_turn_support_and_one_move_bounds) {
    const auto& tables = CubieMoveTables::instance();
    const MisplacedCubiesHeuristic misplaced;
    const OrientationHeuristic orientation;
    CHECK(misplaced.info().admissible);
    CHECK(misplaced.info().consistent);
    CHECK_EQ(misplaced.info().max_value, 3U);
    CHECK(orientation.info().admissible);
    CHECK(orientation.info().consistent);
    CHECK_EQ(orientation.info().max_value, 3U);
    for (std::size_t m = 0; m < kMoveCount; ++m) {
        const auto turn = static_cast<Move>(m);
        unsigned corners = 0;
        unsigned edges = 0;
        for (std::size_t p = 0; p < kCornerCount; ++p) {
            if (tables.corner_perm[m][p] != p) {
                ++corners;
            } else {
                CHECK_EQ(tables.corner_ori[m][p], 0);
            }
        }
        for (std::size_t p = 0; p < kEdgeCount; ++p) {
            if (tables.edge_perm[m][p] != p) {
                ++edges;
            } else {
                CHECK_EQ(tables.edge_ori[m][p], 0);
            }
        }
        CHECK_EQ(corners, 4U);
        CHECK_EQ(edges, 4U);
        const auto state = CubieCube::solved().applied(turn);
        CHECK_EQ(misplaced.estimate(state), 1);
        CHECK(orientation.estimate(state) <= 1);
    }
    CHECK_EQ(orientation.estimate(from_moves(*parse_move_sequence("R"))), 1);
    // A reachable state with all edges flipped and no corners twisted.
    auto edge_flips = CubieCube::solved();
    edge_flips.eo.fill(1);
    CHECK_EQ(misplaced.estimate(edge_flips), 3);
    CHECK_EQ(orientation.estimate(edge_flips), 3);
}

ABYSS_TEST(heuristic_baselines_exhaustive_shallow_distance_and_consistency) {
    const MisplacedCubiesHeuristic misplaced;
    const OrientationHeuristic orientation;
    // Use full canonical bytes for uniqueness, never only a hash.
    std::set<std::array<std::uint8_t, 40>> seen;
    std::vector<CubieCube> layer{CubieCube::solved()};
    seen.insert(layer.front().bytes());
    constexpr std::array<std::size_t, 5> counts{1, 18, 243, 3240, 43239};
    std::size_t transitions = 0;
    for (std::size_t depth = 0; depth < counts.size(); ++depth) {
        REQUIRE(layer.size() == counts[depth]);
        std::vector<CubieCube> next_layer;
        for (const auto& cube : layer) {
            const int a = misplaced.estimate(cube);
            const int b = orientation.estimate(cube);
            CHECK(a <= static_cast<int>(depth));
            CHECK(b <= static_cast<int>(depth));
            CHECK(b <= a);
            for (std::size_t m = 0; m < kMoveCount; ++m) {
                const auto next = cube.applied(static_cast<Move>(m));
                const int next_a = misplaced.estimate(next);
                const int next_b = orientation.estimate(next);
                CHECK(a <= next_a + 1 && next_a <= a + 1);
                CHECK(b <= next_b + 1 && next_b <= b + 1);
                ++transitions;
                if (depth + 1 < counts.size() && seen.insert(next.bytes()).second) {
                    next_layer.push_back(next);
                }
            }
        }
        layer = std::move(next_layer);
    }
    CHECK_EQ(seen.size(), 46741U);
    CHECK_EQ(transitions, 841338U);
}
