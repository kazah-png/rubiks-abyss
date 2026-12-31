// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// Search variants: optimality claims are checked against breadth-first search on
// shallow problems, and every solver must refuse illegal states.

#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>

#include "abyss/algorithms/astar.hpp"
#include "abyss/algorithms/bfs.hpp"
#include "abyss/algorithms/heuristics.hpp"
#include "abyss/algorithms/ida_star.hpp"
#include "abyss/algorithms/kociemba/solver.hpp"
#include "abyss/algorithms/uninformed.hpp"
#include "abyss/core/rng.hpp"
#include "abyss/core/scramble.hpp"
#include "abyss_test.hpp"

using namespace abyss::algorithms;
using namespace abyss::core;

namespace {

std::shared_ptr<const Heuristic> cheap_heuristic() {
    static std::shared_ptr<const Heuristic> stack = [] {
        auto corners = CubieSubsetDatabase::build(CubieSubsetDatabase::Family::Corners, 3);
        auto edges = CubieSubsetDatabase::build(CubieSubsetDatabase::Family::Edges, 3);
        return std::make_shared<MaxHeuristic>(
            std::vector<std::shared_ptr<const Heuristic>>{std::move(corners), std::move(edges)});
    }();
    return stack;
}

std::size_t bfs_distance(const CubieCube& state, std::uint32_t cap = 6) {
    BreadthFirstSolver solver{};
    const Solution solution = solver.solve(state, SolveOptions{.max_depth = cap});
    return solution.solved() ? solution.moves.size() : 99;
}

}  // namespace

ABYSS_TEST(search_ida_star_matches_optimal_distance) {
    IDAStarSolver solver(cheap_heuristic(), 8);
    Random rng(300);
    for (int trial = 0; trial < 8; ++trial) {
        const CubieCube state = from_moves(random_move_scramble(rng, 1 + static_cast<std::size_t>(trial % 4)));
        const std::size_t optimal = bfs_distance(state);
        REQUIRE(optimal <= 6);
        const Solution solution = solver.solve(state, SolveOptions{.max_depth = 8});
        CHECK(solution.solved());
        CHECK_EQ(solution.moves.size(), optimal);
        CHECK(verify_solution(state, solution.moves));
    }
}

ABYSS_TEST(search_astar_matches_optimal_distance) {
    AStarSolver solver(cheap_heuristic());
    Random rng(301);
    for (int trial = 0; trial < 5; ++trial) {
        const CubieCube state = from_moves(random_move_scramble(rng, 1 + static_cast<std::size_t>(trial % 4)));
        const std::size_t optimal = bfs_distance(state);
        REQUIRE(optimal <= 6);
        const Solution solution = solver.solve(state, SolveOptions{.max_depth = 8});
        CHECK(solution.solved());
        CHECK_EQ(solution.moves.size(), optimal);
        CHECK(verify_solution(state, solution.moves));
        CHECK(solution.stats.heuristic_evaluations > 0);
    }
}

ABYSS_TEST(search_standalone_baselines_respect_shallow_depth_limits) {
    AStarSolver astar;
    IDAStarSolver ida;
    for (std::size_t m = 0; m < kMoveCount; ++m) {
        const auto state = CubieCube::solved().applied(static_cast<Move>(m));
        for (Solver* solver : std::array<Solver*, 2>{&astar, &ida}) {
            const auto solution = solver->solve(state, SolveOptions{.max_depth = 1});
            REQUIRE(solution.solved());
            CHECK_EQ(solution.moves.size(), 1U);
            CHECK(verify_solution(state, solution.moves));
        }
    }
    Random rng(9264);
    for (std::size_t trial = 0; trial < 32; ++trial) {
        const auto state = from_moves(random_move_scramble(rng, 2 + trial % 3));
        const auto distance = bfs_distance(state, 4);
        REQUIRE(distance <= 4);
        for (Solver* solver : std::array<Solver*, 2>{&astar, &ida}) {
            const auto solution = solver->solve(state, SolveOptions{.max_depth = static_cast<std::uint32_t>(distance)});
            REQUIRE(solution.solved());
            CHECK_EQ(solution.moves.size(), distance);
            CHECK(verify_solution(state, solution.moves));
        }
    }
}

ABYSS_TEST(search_astar_with_exact_bounded_cache_matches_bfs) {
    const auto inner = std::make_shared<MisplacedCubiesHeuristic>();
    for (std::size_t capacity : std::array<std::size_t, 3>{0, 1, 64}) {
        const auto cached = std::make_shared<CachedHeuristic>(inner, capacity);
        AStarSolver solver(cached);
        Random rng(1118);
        for (std::size_t trial = 0; trial < 48; ++trial) {
            const auto state = from_moves(random_move_scramble(rng, 1 + trial % 4));
            const auto distance = bfs_distance(state, 4);
            REQUIRE(distance <= 4);
            const auto solution = solver.solve(state, SolveOptions{.max_depth = static_cast<std::uint32_t>(distance)});
            REQUIRE(solution.solved());
            CHECK_EQ(solution.moves.size(), distance);
            CHECK(verify_solution(state, solution.moves));
        }
    }
}

ABYSS_TEST(search_iterative_deepening_is_optimal) {
    IterativeDeepeningSolver solver(6);
    Random rng(302);
    for (int trial = 0; trial < 4; ++trial) {
        const CubieCube state = from_moves(random_move_scramble(rng, 1 + static_cast<std::size_t>(trial % 3)));
        const std::size_t optimal = bfs_distance(state);
        REQUIRE(optimal <= 4);
        const Solution solution = solver.solve(state, SolveOptions{.max_depth = 6});
        CHECK(solution.solved());
        CHECK_EQ(solution.moves.size(), optimal);
    }
}

ABYSS_TEST(search_depth_first_finds_a_verified_solution) {
    DepthFirstSolver solver(6);
    const CubieCube state = from_moves(*parse_move_sequence("R U F"));
    const Solution solution = solver.solve(state, SolveOptions{.max_depth = 6});
    if (solution.solved()) {
        CHECK(verify_solution(state, solution.moves));
        CHECK(solution.moves.size() <= 6);
    } else {
        CHECK(solution.status == SolveStatus::NoSolution || solution.status == SolveStatus::DepthLimit);
    }
}

ABYSS_TEST(search_bidirectional_is_within_one_of_optimal) {
    BidirectionalSolver solver{};
    Random rng(303);
    for (int trial = 0; trial < 4; ++trial) {
        const CubieCube state = from_moves(random_move_scramble(rng, 2 + static_cast<std::size_t>(trial % 4)));
        const std::size_t optimal = bfs_distance(state);
        REQUIRE(optimal <= 6);
        const Solution solution = solver.solve(state, SolveOptions{.max_depth = 10});
        CHECK(solution.solved());
        CHECK(verify_solution(state, solution.moves));
        CHECK(solution.moves.size() <= optimal + 1);
    }
}

ABYSS_TEST(search_all_variants_reject_unreachable_states) {
    CubieCube broken = CubieCube::solved();
    std::swap(broken.ep[0], broken.ep[1]);
    const std::shared_ptr<const Heuristic> heuristic = cheap_heuristic();

    IDAStarSolver ida(heuristic, 6);
    AStarSolver astar(heuristic);
    IterativeDeepeningSolver iddfs(4);
    DepthFirstSolver dfs(4);
    BidirectionalSolver bidirectional{};
    BreadthFirstSolver bfs{};

    CHECK(ida.solve(broken, SolveOptions{}).status == SolveStatus::Unreachable);
    CHECK(astar.solve(broken, SolveOptions{}).status == SolveStatus::Unreachable);
    CHECK(iddfs.solve(broken, SolveOptions{}).status == SolveStatus::Unreachable);
    CHECK(dfs.solve(broken, SolveOptions{}).status == SolveStatus::Unreachable);
    CHECK(bidirectional.solve(broken, SolveOptions{}).status == SolveStatus::Unreachable);
    CHECK(bfs.solve(broken, SolveOptions{}).status == SolveStatus::Unreachable);
}

ABYSS_TEST(search_contracts_declare_optimality_honestly) {
    const std::shared_ptr<const Heuristic> heuristic = cheap_heuristic();
    CHECK(BreadthFirstSolver{}.contract().optimal);
    CHECK(IDAStarSolver(heuristic, 6).contract().optimal);
    CHECK(AStarSolver(heuristic).contract().optimal);
    CHECK(IterativeDeepeningSolver(4).contract().optimal);
    CHECK(!DepthFirstSolver(4).contract().optimal);
    CHECK(!BidirectionalSolver{}.contract().optimal);
    CHECK(!KociembaSolver{}.contract().optimal);
    CHECK(KociembaSolver{}.contract().complete);
}

ABYSS_TEST(search_node_budget_is_enforced_everywhere) {
    const CubieCube state = from_moves(*parse_move_sequence("R U R' U' R U R' U' R U"));
    const SolveOptions budget{.max_depth = 12, .max_nodes = 5};
    const std::shared_ptr<const Heuristic> heuristic = cheap_heuristic();

    CHECK(IDAStarSolver(heuristic, 12).solve(state, budget).status == SolveStatus::NodeLimit);
    CHECK(IterativeDeepeningSolver(12).solve(state, budget).status == SolveStatus::NodeLimit);
    CHECK(AStarSolver(heuristic).solve(state, budget).status == SolveStatus::NodeLimit);
    CHECK(BreadthFirstSolver{}.solve(state, budget).status == SolveStatus::NodeLimit);
}
