// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors

#include "abyss/algorithms/search.hpp"

#include "abyss/core/validation.hpp"

namespace abyss::algorithms {

std::string_view to_string(SolveStatus status) {
    switch (status) {
        case SolveStatus::AlreadySolved:
            return "already_solved";
        case SolveStatus::Solved:
            return "solved";
        case SolveStatus::NoSolution:
            return "no_solution";
        case SolveStatus::DepthLimit:
            return "depth_limit";
        case SolveStatus::NodeLimit:
            return "node_limit";
        case SolveStatus::TimeLimit:
            return "time_limit";
        case SolveStatus::Cancelled:
            return "cancelled";
        case SolveStatus::Unreachable:
            return "unreachable";
        case SolveStatus::VerificationFailed:
            return "verification_failed";
    }
    return "unknown";
}

json::Value SearchStats::to_json(core::Metric metric, std::size_t solution_length) const {
    json::Value value = json::Value::object();
    value["nodes_expanded"] = static_cast<std::size_t>(nodes_expanded);
    value["nodes_generated"] = static_cast<std::size_t>(nodes_generated);
    value["heuristic_evaluations"] = static_cast<std::size_t>(heuristic_evaluations);
    value["solutions_checked"] = static_cast<std::size_t>(solutions_checked);
    value["peak_memory_bytes"] = static_cast<std::size_t>(peak_memory_bytes);
    value["max_depth_reached"] = static_cast<std::size_t>(max_depth_reached);
    value["elapsed_seconds"] = elapsed_seconds;
    value["nodes_per_second"] = elapsed_seconds > 0.0 ? static_cast<double>(nodes_expanded) / elapsed_seconds : 0.0;
    value["metric"] = core::metric_name(metric);
    value["solution_length"] = static_cast<std::size_t>(solution_length);
    return value;
}

std::size_t Solution::length(core::Metric metric) const noexcept {
    return static_cast<std::size_t>(core::sequence_cost(moves, metric));
}

std::string Solution::to_string() const {
    std::string text = std::string("status=") + std::string(abyss::algorithms::to_string(status));
    text += " length=" + std::to_string(moves.size());
    text += " nodes=" + std::to_string(stats.nodes_expanded);
    if (!moves.empty()) {
        text += " moves=" + core::MoveSequence(moves).to_string();
    }
    return text;
}

bool verify_solution(const core::CubieCube& start, std::span<const core::Move> moves) {
    core::CubieCube state = start;
    for (const core::Move move : moves) {
        state.apply(move);
    }
    return state.is_solved();
}

}  // namespace abyss::algorithms
