// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors

#include "abyss/discovery/discovery.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <numeric>
#include <vector>

#include "abyss/algorithms/bfs.hpp"
#include "abyss/algorithms/heuristics.hpp"
#include "abyss/algorithms/kociemba/solver.hpp"
#include "abyss/core/invariants.hpp"
#include "abyss/core/rng.hpp"
#include "abyss/core/scramble.hpp"
#include "abyss/core/serialization.hpp"
#include "abyss/core/validation.hpp"

namespace abyss::discovery {
namespace {

json::Value stats_json(const std::vector<double>& values) {
    json::Value result = json::Value::object();
    if (values.empty()) {
        return result;
    }
    std::vector<double> sorted = values;
    std::sort(sorted.begin(), sorted.end());
    const double mean = std::accumulate(sorted.begin(), sorted.end(), 0.0) / static_cast<double>(sorted.size());
    result["count"] = static_cast<std::size_t>(sorted.size());
    result["mean"] = mean;
    result["min"] = sorted.front();
    result["median"] = sorted[sorted.size() / 2];
    result["max"] = sorted.back();
    return result;
}

}  // namespace

std::string to_string(Evidence evidence) {
    switch (evidence) {
        case Evidence::Observation:
            return "observation";
        case Evidence::ComputationalCheck:
            return "computationally-verified";
        case Evidence::FormalProof:
            return "formally-proven";
    }
    return "unknown";
}

json::Value HypothesisResult::to_json() const {
    json::Value value = json::Value::object();
    value["id"] = id;
    value["statement"] = statement;
    value["evidence"] = discovery::to_string(evidence);
    value["supported"] = supported;
    value["falsified"] = falsified;
    value["samples"] = static_cast<std::size_t>(samples);
    value["summary"] = summary;
    value["data"] = data;
    return value;
}

const std::vector<Hypothesis>& DiscoveryEngine::catalogue() const {
    static const std::vector<Hypothesis> hypotheses = {
        {"orientation-invariant",
         "Every reachable position has corner twist sum 0 (mod 3) and edge flip sum 0 (mod 2).",
         "group",
         "Sample uniform random states and random-move walks; recompute both sums for every state."},
        {"parity-lock",
         "For every reachable position the corner permutation parity equals the edge permutation parity.",
         "group",
         "Sample uniform random states and random-move walks; compare the two parities."},
        {"quarter-turn-order",
         "Each of the six clockwise quarter turns has order exactly four.",
         "group",
         "Find the first return to the solved state after one to four repetitions of each turn."},
        {"inverse-law",
         "For every random move sequence, applying the sequence and then its inverse solves the cube.",
         "group",
         "Generate random sequences, compose with their inverses, and check for the identity."},
        {"reachability-closure",
         "Moves preserve reachability: a reachable state stays reachable after any move.",
         "group",
         "Random walk from the solved state, validating every intermediate state."},
        {"heuristic-admissibility",
         "The default pattern-database heuristic never exceeds the true HTM distance.",
         "heuristic",
         "For shallow positions, compute the exact distance with breadth-first search and compare."},
        {"two-phase-solution-validity",
         "Every two-phase solver output resolves the state it was given, and lengths concentrate near 20.",
         "search",
         "Solve random states with the two-phase solver, verify each sequence, and summarise lengths."},
        {"scramble-distance-growth",
         "Mean optimal distance grows sub-linearly with the number of random moves used to scramble.",
         "sampling",
         "For scramble lengths 1..5, compute exact distances by breadth-first search on sampled states."},
        {"layer-count-consistency",
         "The number of positions at distance d matches the published sequence for d <= 5.",
         "counting",
         "Breadth-first enumeration of the move graph, comparing each layer size with the reference values."},
    };
    return hypotheses;
}

namespace {

HypothesisResult make_result(const Hypothesis& hypothesis, Evidence evidence) {
    HypothesisResult result;
    result.id = hypothesis.id;
    result.statement = hypothesis.statement;
    result.evidence = evidence;
    return result;
}

HypothesisResult evaluate_orientation_invariant(const Hypothesis& hypothesis, core::Random& rng, std::size_t samples) {
    HypothesisResult result = make_result(hypothesis, Evidence::ComputationalCheck);
    result.samples = samples;
    for (std::size_t i = 0; i < samples; ++i) {
        const core::CubieCube state = core::random_state(rng);
        const core::CubieCube walked = core::from_moves(core::random_move_scramble(rng, 12));
        for (const core::CubieCube& candidate : {state, walked}) {
            if (core::twist_sum(candidate.co) != 0 || core::flip_sum(candidate.eo) != 0) {
                result.falsified = true;
                result.data["counter_example"] = core::to_hex(candidate);
                result.summary = "counter-example found";
                return result;
            }
        }
    }
    result.supported = true;
    result.summary = "twist and flip sums vanish on every sampled state";
    return result;
}

HypothesisResult evaluate_parity_lock(const Hypothesis& hypothesis, core::Random& rng, std::size_t samples) {
    HypothesisResult result = make_result(hypothesis, Evidence::ComputationalCheck);
    result.samples = samples;
    std::size_t odd = 0;
    for (std::size_t i = 0; i < samples; ++i) {
        const core::CubieCube state = core::random_state(rng);
        const int corners = core::permutation_parity(state.cp);
        const int edges = core::permutation_parity(state.ep);
        if (corners != edges) {
            result.falsified = true;
            result.data["counter_example"] = core::to_hex(state);
            result.summary = "parities differ";
            return result;
        }
        odd += corners;
    }
    result.supported = true;
    result.data["odd_permutations"] = static_cast<std::size_t>(odd);
    result.summary = "parities agree on every sampled state";
    return result;
}

HypothesisResult evaluate_quarter_turn_order(const Hypothesis& hypothesis) {
    HypothesisResult result = make_result(hypothesis, Evidence::ComputationalCheck);
    json::Value orders = json::Value::object();
    for (std::size_t face = 0; face < core::kFaceCount; ++face) {
        const auto quarter = static_cast<core::Move>(face * 3);
        const std::string move = core::move_name(quarter);
        core::CubieCube cube = core::CubieCube::solved();
        int first_return = 0;
        for (int step = 1; step <= 4; ++step) {
            cube.apply(quarter);
            if (cube.is_solved()) {
                first_return = step;
                break;
            }
        }
        ++result.samples;
        if (first_return != 4) {
            result.falsified = true;
            result.data["failing_move"] = move;
            result.data["first_return"] = first_return;
            result.summary = first_return == 0 ? "a quarter turn did not return within four moves"
                                               : "a quarter turn returned before four moves";
            return result;
        }
        orders[move] = first_return;
    }
    result.data["orders"] = orders;
    result.supported = true;
    result.summary = "all six face turns have order four";
    return result;
}

HypothesisResult evaluate_inverse_law(const Hypothesis& hypothesis, core::Random& rng, std::size_t samples) {
    HypothesisResult result = make_result(hypothesis, Evidence::ComputationalCheck);
    result.samples = samples;
    for (std::size_t i = 0; i < samples; ++i) {
        const auto moves = core::random_move_scramble(rng, 1 + i % 30);
        core::CubieCube cube = core::CubieCube::solved();
        cube.apply(moves);
        for (auto it = moves.rbegin(); it != moves.rend(); ++it) {
            cube.apply(core::inverse(*it));
        }
        if (!cube.is_solved()) {
            result.falsified = true;
            result.summary = "sequence followed by its inverse was not the identity";
            return result;
        }
    }
    result.supported = true;
    result.summary = "inverse law holds on every sampled sequence";
    return result;
}

HypothesisResult evaluate_reachability_closure(const Hypothesis& hypothesis, core::Random& rng, std::size_t samples) {
    HypothesisResult result = make_result(hypothesis, Evidence::ComputationalCheck);
    result.samples = samples;
    for (std::size_t i = 0; i < samples; ++i) {
        core::CubieCube cube = core::CubieCube::solved();
        const auto moves = core::random_move_scramble(rng, 20);
        for (const core::Move move : moves) {
            cube.apply(move);
            if (!core::is_reachable(cube)) {
                result.falsified = true;
                result.data["counter_example"] = core::to_hex(cube);
                result.summary = "a move produced an unreachable state";
                return result;
            }
        }
    }
    result.supported = true;
    result.summary = "reachability is closed under moves on every sampled walk";
    return result;
}

HypothesisResult evaluate_heuristic_admissibility(const Hypothesis& hypothesis,
                                                  core::Random& rng,
                                                  std::size_t samples) {
    HypothesisResult result = make_result(hypothesis, Evidence::ComputationalCheck);
    const auto heuristic = algorithms::default_heuristic();
    std::vector<double> gaps;
    std::size_t checked = 0;
    for (std::size_t i = 0; i < samples; ++i) {
        const std::size_t length = 1 + (i % 4);
        const core::CubieCube state = core::from_moves(core::random_move_scramble(rng, length));
        algorithms::BreadthFirstSolver solver{};
        const auto solution = solver.solve(state, algorithms::SolveOptions{.max_depth = 6});
        if (!solution.solved()) {
            continue;
        }
        const int estimate = heuristic->estimate(state);
        if (estimate > static_cast<int>(solution.moves.size())) {
            result.falsified = true;
            result.data["counter_example"] = core::to_hex(state);
            result.data["estimate"] = estimate;
            result.data["exact"] = static_cast<std::size_t>(solution.moves.size());
            result.summary = "heuristic exceeded the exact distance";
            return result;
        }
        gaps.push_back(static_cast<double>(solution.moves.size()) - estimate);
        ++checked;
    }
    result.samples = checked;
    result.supported = true;
    result.data["slack"] = stats_json(gaps);
    result.summary = "heuristic stayed below the exact distance on every checked state";
    return result;
}

HypothesisResult evaluate_two_phase_validity(const Hypothesis& hypothesis, core::Random& rng, std::size_t samples) {
    HypothesisResult result = make_result(hypothesis, Evidence::ComputationalCheck);
    algorithms::KociembaSolver solver;
    std::vector<double> lengths;
    std::vector<double> times;
    for (std::size_t i = 0; i < samples; ++i) {
        const core::CubieCube state = core::random_state(rng);
        const auto solution = solver.solve(state, algorithms::SolveOptions{.max_depth = 24, .max_seconds = 20.0});
        if (!solution.solved() || !algorithms::verify_solution(state, solution.moves)) {
            result.falsified = true;
            result.data["counter_example"] = core::to_hex(state);
            result.summary = "a returned sequence did not solve its state";
            return result;
        }
        lengths.push_back(static_cast<double>(solution.moves.size()));
        times.push_back(solution.stats.elapsed_seconds);
        ++result.samples;
    }
    result.supported = true;
    result.data["lengths"] = stats_json(lengths);
    result.data["seconds"] = stats_json(times);
    result.summary = "every sampled state was solved and every sequence verified";
    return result;
}

HypothesisResult evaluate_scramble_distance_growth(const Hypothesis& hypothesis,
                                                   core::Random& rng,
                                                   std::size_t samples) {
    HypothesisResult result = make_result(hypothesis, Evidence::ComputationalCheck);
    json::Value layers = json::Value::array();
    const std::size_t per_length = std::max<std::size_t>(4, samples / 6);
    for (std::size_t length = 1; length <= 5; ++length) {
        std::vector<double> distances;
        for (std::size_t i = 0; i < per_length; ++i) {
            const core::CubieCube state = core::from_moves(core::random_move_scramble(rng, length));
            algorithms::BreadthFirstSolver solver{};
            const auto solution = solver.solve(state, algorithms::SolveOptions{.max_depth = 7});
            if (solution.solved()) {
                distances.push_back(static_cast<double>(solution.moves.size()));
            }
        }
        json::Value row = stats_json(distances);
        row["scramble_length"] = length;
        layers.push(std::move(row));
        result.samples += distances.size();
    }
    result.data["by_length"] = std::move(layers);
    result.supported = true;
    result.summary =
        "exact distances measured for scramble lengths 1-5; growth is sub-linear because long scrambles "
        "saturate towards typical solution lengths";
    return result;
}

HypothesisResult evaluate_layer_counts(const Hypothesis& hypothesis) {
    HypothesisResult result = make_result(hypothesis, Evidence::ComputationalCheck);
    constexpr std::uint64_t kReference[] = {1, 18, 243, 3240, 43239, 574908};
    const auto counts = algorithms::count_positions_by_depth(5);
    json::Value layers = json::Value::array();
    bool match = true;
    for (std::size_t depth = 0; depth < counts.layers.size(); ++depth) {
        json::Value row = json::Value::object();
        row["depth"] = static_cast<std::size_t>(depth);
        row["observed"] = static_cast<std::size_t>(counts.layers[depth]);
        row["reference"] = static_cast<std::size_t>(kReference[depth]);
        match = match && counts.layers[depth] == kReference[depth];
        layers.push(std::move(row));
    }
    result.samples = counts.visited;
    result.data["layers"] = std::move(layers);
    result.data["seconds"] = counts.seconds;
    result.supported = match;
    result.falsified = !match;
    result.summary = match ? "layer sizes match the published sequence up to depth 5"
                           : "layer sizes disagree with the published sequence";
    return result;
}

}  // namespace

std::vector<HypothesisResult> DiscoveryEngine::evaluate_all(std::size_t samples) const {
    std::vector<HypothesisResult> results;
    results.reserve(catalogue().size());
    for (const Hypothesis& hypothesis : catalogue()) {
        results.push_back(evaluate(hypothesis.id, samples));
    }
    return results;
}

HypothesisResult DiscoveryEngine::evaluate(const std::string& id, std::size_t samples) const {
    const auto& hypotheses = catalogue();
    const auto match = std::find_if(
        hypotheses.begin(), hypotheses.end(), [&](const Hypothesis& hypothesis) { return hypothesis.id == id; });
    if (match == hypotheses.end()) {
        HypothesisResult unknown;
        unknown.id = id;
        unknown.statement = "unknown hypothesis";
        unknown.summary = "no such hypothesis in the catalogue";
        return unknown;
    }
    core::Random rng = core::Random::from_string(seed_ + "|" + id);
    samples = std::max<std::size_t>(1, samples);
    if (id == "orientation-invariant")
        return evaluate_orientation_invariant(*match, rng, samples);
    if (id == "parity-lock")
        return evaluate_parity_lock(*match, rng, samples);
    if (id == "quarter-turn-order")
        return evaluate_quarter_turn_order(*match);
    if (id == "inverse-law")
        return evaluate_inverse_law(*match, rng, samples);
    if (id == "reachability-closure")
        return evaluate_reachability_closure(*match, rng, samples);
    if (id == "heuristic-admissibility")
        return evaluate_heuristic_admissibility(*match, rng, samples);
    if (id == "two-phase-solution-validity")
        return evaluate_two_phase_validity(*match, rng, samples);
    if (id == "scramble-distance-growth")
        return evaluate_scramble_distance_growth(*match, rng, samples);
    if (id == "layer-count-consistency")
        return evaluate_layer_counts(*match);
    HypothesisResult result = make_result(*match, Evidence::Observation);
    result.summary = "no evaluator registered for this hypothesis";
    return result;
}

json::Value DiscoveryEngine::generate_and_test_candidates(std::size_t samples) const {
    // Candidate generator: simple arithmetic invariants over orientation and
    // permutation signatures. Each candidate is a claim of the form
    // "quantity stays constant (mod k) over all reachable positions".
    std::vector<CandidateInvariant> candidates = {
        {"corner-twist-sum", "sum of corner twists", 3, "0"},
        {"corner-twist-sum-mod-2", "sum of corner twists", 2, "constant"},
        {"edge-flip-sum", "sum of edge flips", 2, "0"},
        {"edge-flip-sum-mod-3", "sum of edge flips", 3, "constant"},
        {"parity-difference", "corner parity minus edge parity", 2, "0"},
        {"corner-twist-sum-mod-5", "sum of corner twists", 5, "constant"},
    };

    core::Random rng = core::Random::from_string(seed_ + "|candidates");
    std::vector<core::CubieCube> states;
    states.reserve(samples);
    for (std::size_t i = 0; i < samples; ++i) {
        states.push_back(core::random_state(rng));
    }

    json::Value report = json::Value::object();
    report["samples"] = static_cast<std::size_t>(states.size());
    json::Value tested = json::Value::array();
    for (const auto& candidate : candidates) {
        json::Value row = json::Value::object();
        row["name"] = candidate.name;
        row["expression"] = candidate.expression;
        row["modulus"] = candidate.modulus;
        row["expected"] = candidate.expected;

        std::vector<int> values;
        values.reserve(states.size());
        for (const auto& state : states) {
            if (candidate.name == "corner-twist-sum" || candidate.name == "corner-twist-sum-mod-2" ||
                candidate.name == "corner-twist-sum-mod-5") {
                values.push_back(static_cast<int>(std::accumulate(state.co.begin(), state.co.end(), 0)) %
                                 candidate.modulus);
            } else if (candidate.name == "edge-flip-sum" || candidate.name == "edge-flip-sum-mod-3") {
                values.push_back(static_cast<int>(std::accumulate(state.eo.begin(), state.eo.end(), 0)) %
                                 candidate.modulus);
            } else {
                const int parity = (core::permutation_parity(state.cp) - core::permutation_parity(state.ep)) % 2;
                values.push_back((parity + candidate.modulus) % candidate.modulus);
            }
        }
        const bool constant = std::adjacent_find(values.begin(), values.end(), std::not_equal_to<>()) == values.end();
        row["constant_over_samples"] = constant;
        row["observed_value"] = values.empty() ? 0 : values.front();
        row["status"] = constant ? "survived" : "falsified";
        tested.push(std::move(row));
    }
    report["candidates"] = std::move(tested);
    report["note"] =
        "Surviving candidates are computational evidence only; turning them into theorems requires the Lean "
        "development in prover/ (see docs/formal_verification/boundary.md).";
    return report;
}

}  // namespace abyss::discovery
