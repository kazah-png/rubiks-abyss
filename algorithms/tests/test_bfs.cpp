// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// Breadth-first search, and the strongest available check that the move
// generator is correct: the number of positions at each distance from solved
// must reproduce the published counts (OEIS A080601) exactly.

#include <cstdint>
#include <string>
#include <vector>

#include "abyss/algorithms/bfs.hpp"
#include "abyss/core/rng.hpp"
#include "abyss/core/scramble.hpp"
#include "abyss/core/validation.hpp"
#include "abyss_test.hpp"

using namespace abyss::algorithms;
using namespace abyss::core;

namespace {

// Exact position counts for the 3x3x3 in the half-turn metric (OEIS A080601).
constexpr std::uint64_t kKnownLayers[] = {1, 18, 243, 3240, 43239, 574908, 7618438, 100803036};

}  // namespace

ABYSS_TEST(bfs_position_counts_match_known_sequence) {
    // Depth 4 (46,741 states) keeps the unit-test suite quick; the verification
    // tool in tools/table_generator replays deeper layers on demand.
    const LayerCounts counts = count_positions_by_depth(4);
    CHECK(!counts.truncated);
    REQUIRE(counts.layers.size() == 5);
    for (std::size_t depth = 0; depth < counts.layers.size(); ++depth) {
        CHECK_EQ(counts.layers[depth], kKnownLayers[depth]);
    }
    CHECK_EQ(counts.visited, static_cast<std::uint64_t>(46741));
}

ABYSS_TEST(bfs_solves_shallow_scrambles_optimally) {
    // Every 4-move scramble must be solved in at most 4 moves, and BFS is
    // optimal, so the reported length is the true distance.
    BreadthFirstSolver solver{};
    std::uint64_t solved = 0;
    Random rng(2026);
    for (int trial = 0; trial < 20; ++trial) {
        const auto scramble = random_move_scramble(rng, 4);
        const CubieCube state = from_moves(scramble);
        const Solution solution = solver.solve(state, SolveOptions{.max_depth = 8});
        CHECK(solution.solved());
        CHECK(solution.moves.size() <= 4);
        CHECK(verify_solution(state, solution.moves));
        ++solved;
    }
    CHECK_EQ(solved, static_cast<std::uint64_t>(20));
}

ABYSS_TEST(bfs_reports_identity_and_invalid_inputs) {
    BreadthFirstSolver solver{};
    const Solution trivial = solver.solve(CubieCube::solved(), SolveOptions{});
    CHECK(trivial.status == SolveStatus::AlreadySolved);
    CHECK(trivial.moves.empty());

    CubieCube broken = CubieCube::solved();
    std::swap(broken.cp[0], broken.cp[1]);
    const Solution invalid = solver.solve(broken, SolveOptions{});
    CHECK(invalid.status == SolveStatus::Unreachable);
}

ABYSS_TEST(bfs_respects_depth_and_node_limits) {
    BreadthFirstSolver solver{};
    const CubieCube state = from_moves(*parse_move_sequence("R U R' U' R U R' U'"));
    const Solution shallow = solver.solve(state, SolveOptions{.max_depth = 3});
    CHECK(shallow.status == SolveStatus::DepthLimit);
    CHECK(shallow.moves.empty());

    const Solution budget = solver.solve(state, SolveOptions{.max_depth = 12, .max_nodes = 10});
    CHECK(budget.status == SolveStatus::NodeLimit);
}

ABYSS_TEST(bfs_reports_memory_and_search_statistics) {
    BreadthFirstSolver solver{};
    const CubieCube state = from_moves(*parse_move_sequence("F R U"));
    const Solution solution = solver.solve(state, SolveOptions{.max_depth = 6});
    REQUIRE(solution.solved());
    CHECK(solution.stats.nodes_expanded > 0);
    CHECK(solution.stats.nodes_generated > solution.stats.nodes_expanded);
    CHECK(solution.stats.peak_memory_bytes > 0);
    CHECK(solution.stats.elapsed_seconds >= 0.0);
    const std::string text = solution.to_string();
    CHECK(text.find("status=solved") != std::string::npos);
}
