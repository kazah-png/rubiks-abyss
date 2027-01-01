// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors

#include <atomic>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "abyss/cli/cli.hpp"
#include "abyss/core/facelet.hpp"
#include "abyss/core/rng.hpp"
#include "abyss/core/scramble.hpp"
#include "abyss/core/serialization.hpp"
#include "abyss/core/validation.hpp"
#include "abyss/data/database.hpp"
#include "abyss/data/records.hpp"

namespace abyss::cli {
namespace {

const std::vector<std::string_view> kSolveFlags = {"--state",
                                                   "--scramble",
                                                   "--seed",
                                                   "--algorithm",
                                                   "--metric",
                                                   "--max-depth",
                                                   "--max-nodes",
                                                   "--max-seconds",
                                                   "--json",
                                                   "--db",
                                                   "--record",
                                                   "--cache-dir",
                                                   "--quiet"};

const std::vector<std::string_view> kScrambleFlags = {
    "--length", "--seed", "--random-state", "--count", "--json", "--quiet"};

const std::vector<std::string_view> kValidateFlags = {"--state", "--scramble", "--seed", "--json", "--quiet"};

const std::vector<std::string_view> kInspectFlags = {"--state", "--scramble", "--seed", "--json", "--quiet"};

const std::vector<std::string_view> kReplayFlags = {"--state", "--scramble", "--moves", "--json", "--quiet"};

CommandResult usage_error(const std::vector<std::string>& unknown, const std::vector<std::string_view>& known) {
    CommandResult result;
    result.code = ExitCode::Usage;
    if (!unknown.empty()) {
        result.message = "unknown option '" + unknown.front() + "'";
    } else {
        result.message = "invalid arguments; accepted options:";
        for (const auto flag : known) {
            result.message += " " + std::string(flag);
        }
    }
    return result;
}

std::string format_seconds(double seconds) {
    std::ostringstream out;
    out << std::fixed << std::setprecision(3) << seconds << " s";
    return out.str();
}

json::Value solution_json(const StateInput& input,
                          const algorithms::Solution& solution,
                          std::string_view algorithm,
                          core::Metric metric) {
    json::Value value = json::Value::object();
    value["algorithm"] = std::string(algorithm);
    value["metric"] = core::metric_name(metric);
    value["status"] = std::string(algorithms::to_string(solution.status));
    value["solution"] = core::MoveSequence(solution.moves).to_string();
    value["length"] = static_cast<std::size_t>(core::sequence_cost(solution.moves, metric));
    value["turns"] = static_cast<std::size_t>(solution.moves.size());
    value["verified"] = solution.solved() && algorithms::verify_solution(input.cube, solution.moves);
    value["stats"] = solution.stats.to_json(metric, solution.moves.size());
    value["state"] = core::describe(input.cube);
    value["state_source"] = input.source;
    value["state_detail"] = input.detail;
    return value;
}

}  // namespace

CommandResult run_solve(const Arguments& arguments, const Settings& settings) {
    CommandResult result;
    if (const auto unknown = arguments.unknown_flags(kSolveFlags); !unknown.empty()) {
        return usage_error(unknown, kSolveFlags);
    }

    std::string error;
    const auto input = resolve_state(arguments, settings, &error);
    if (!input.has_value()) {
        result.code = ExitCode::Usage;
        result.message = error;
        return result;
    }
    const core::ValidationReport validation = core::validate(input->cube);
    if (!validation.reachable()) {
        result.code = ExitCode::InvalidState;
        result.message = "state is " + core::to_string(validation.status);
        for (const auto& issue : validation.issues) {
            result.message += "\n  - " + issue;
        }
        return result;
    }

    const std::string algorithm = arguments.value_or("--algorithm", "kociemba");
    const auto metric = core::parse_metric(arguments.value_or("--metric", "HTM"));
    if (!metric.has_value()) {
        result.code = ExitCode::Usage;
        result.message = "unknown metric (expected HTM, QTM or STM)";
        return result;
    }
    auto solver = make_solver(algorithm, settings, &error);
    if (!solver) {
        result.code = ExitCode::Usage;
        result.message = error;
        return result;
    }

    algorithms::SolveOptions options;
    options.max_depth = static_cast<std::uint32_t>(arguments.integer("--max-depth").value_or(24));
    options.max_nodes = static_cast<std::uint64_t>(arguments.integer("--max-nodes").value_or(0));
    options.max_seconds = arguments.real("--max-seconds").value_or(0.0);

    const algorithms::Solution solution = solver->solve(input->cube, options);

    if (settings.json_output) {
        print_json(solution_json(*input, solution, algorithm, *metric));
    } else {
        print_line("algorithm: " + algorithm + "  metric: " + core::metric_name(*metric));
        print_line("state:     " + input->source + (input->detail.empty() ? "" : " (" + input->detail + ")"));
        print_line("status:    " + std::string(algorithms::to_string(solution.status)));
        if (solution.solved()) {
            print_line("solution:  " + core::MoveSequence(solution.moves).to_string() + "   [" +
                       std::to_string(solution.moves.size()) + " turns, " +
                       std::to_string(core::sequence_cost(solution.moves, *metric)) + " " + core::metric_name(*metric) +
                       "]");
            const bool verified = algorithms::verify_solution(input->cube, solution.moves);
            print_line(std::string("verified:  ") + (verified ? "yes" : "NO - internal inconsistency"));
        }
        print_line("search:    " + std::to_string(solution.stats.nodes_expanded) + " nodes expanded, " +
                   std::to_string(solution.stats.nodes_generated) + " generated, " +
                   format_seconds(solution.stats.elapsed_seconds));
    }

    if (arguments.has("--record") || arguments.has("--db") || !settings.database_path.empty()) {
        try {
            data::Database database = data::Database::open(effective_database_path(settings));
            data::Experiment record;
            record.id = data::new_experiment_id();
            record.name = "cli-solve";
            record.kind = "solve";
            record.algorithm = algorithm;
            record.metric = core::metric_name(*metric);
            record.seed = arguments.value_or("--seed", input->detail);
            record.software_version = data::software_version();
            record.environment = data::environment_description();
            record.started_at = data::utc_timestamp();
            record.duration_seconds = solution.stats.elapsed_seconds;
            record.status = std::string(algorithms::to_string(solution.status));
            record.config["max_depth"] = static_cast<std::size_t>(options.max_depth);
            record.config["max_nodes"] = static_cast<std::size_t>(options.max_nodes);
            record.config["max_seconds"] = options.max_seconds;
            record.result = solution_json(*input, solution, algorithm, *metric);
            database.record(record);
            data::SolveRecord solve = data::make_solve_record(record.id, input->cube, solution);
            solve.algorithm = algorithm;
            solve.metric = core::metric_name(*metric);
            database.record(solve);
            if (!settings.json_output && !settings.quiet) {
                print_line("recorded:  " + database.path() + " (" + record.id + ")");
            }
        } catch (const std::exception& exception) {
            result.code = ExitCode::Failure;
            result.message = std::string("could not record the run: ") + exception.what();
            return result;
        }
    }

    if (!solution.solved()) {
        result.code = ExitCode::Failure;
        result.message = "no solution produced (" + std::string(algorithms::to_string(solution.status)) + ")";
    }
    return result;
}

CommandResult run_scramble(const Arguments& arguments, const Settings& settings) {
    (void)settings;
    CommandResult result;
    if (const auto unknown = arguments.unknown_flags(kScrambleFlags); !unknown.empty()) {
        return usage_error(unknown, kScrambleFlags);
    }
    const std::string seed = arguments.value_or("--seed", "abyss-default");
    const auto length = arguments.integer("--length").value_or(25);
    const auto count = arguments.integer("--count").value_or(1);
    if (length <= 0 || count <= 0) {
        result.code = ExitCode::Usage;
        result.message = "--length and --count must be positive";
        return result;
    }
    core::Random rng = core::Random::from_string(seed);

    if (arguments.has("--random-state")) {
        json::Value list = json::Value::array();
        for (std::int64_t i = 0; i < count; ++i) {
            const core::CubieCube state = core::random_state(rng);
            json::Value entry = core::describe(state);
            entry["index"] = static_cast<std::size_t>(i);
            list.push(std::move(entry));
        }
        if (settings.json_output) {
            json::Value document = json::Value::object();
            document["seed"] = seed;
            document["states"] = std::move(list);
            print_json(document);
        } else {
            for (const auto& entry : list.items()) {
                print_line(entry.string_at("hex") + "  " + entry.string_at("facelets"));
            }
        }
        return result;
    }

    json::Value scrambles = json::Value::array();
    std::vector<std::string> lines;
    for (std::int64_t i = 0; i < count; ++i) {
        const auto moves = core::random_move_scramble(rng, static_cast<std::size_t>(length));
        const core::CubieCube state = core::from_moves(moves);
        const std::string text = core::MoveSequence(moves).to_string();
        lines.push_back(text);
        json::Value entry = json::Value::object();
        entry["moves"] = text;
        entry["turns"] = static_cast<std::size_t>(moves.size());
        entry["state"] = core::describe(state);
        scrambles.push(std::move(entry));
    }

    if (settings.json_output) {
        json::Value document = json::Value::object();
        document["seed"] = seed;
        document["length"] = static_cast<std::size_t>(length);
        document["distribution"] = "random-move (no consecutive face repeats)";
        document["scrambles"] = std::move(scrambles);
        print_json(document);
    } else {
        for (const auto& line : lines) {
            print_line(line);
        }
    }
    return result;
}

CommandResult run_validate(const Arguments& arguments, const Settings& settings) {
    CommandResult result;
    if (const auto unknown = arguments.unknown_flags(kValidateFlags); !unknown.empty()) {
        return usage_error(unknown, kValidateFlags);
    }
    std::string error;
    const auto input = resolve_state(arguments, settings, &error);
    if (!input.has_value()) {
        result.code = ExitCode::Usage;
        result.message = error;
        return result;
    }
    const core::ValidationReport report = core::validate(input->cube);
    if (settings.json_output) {
        json::Value document = json::Value::object();
        document["status"] = core::to_string(report.status);
        document["valid"] = report.valid();
        document["reachable"] = report.reachable();
        document["twist_sum"] = report.corner_twist_sum;
        document["flip_sum"] = report.edge_flip_sum;
        document["corner_parity"] = report.corner_permutation_parity;
        document["edge_parity"] = report.edge_permutation_parity;
        json::Value issues = json::Value::array();
        for (const auto& issue : report.issues) {
            issues.push(issue);
        }
        document["issues"] = std::move(issues);
        const auto state = core::describe(input->cube);
        document["facelets"] = *state.find("facelets");
        document["state"] = state;
        print_json(document);
    } else {
        print_line(std::string("status:     ") + core::to_string(report.status));
        print_line("twist sum:  " + std::to_string(report.corner_twist_sum) + " (mod 3)");
        print_line("flip sum:   " + std::to_string(report.edge_flip_sum) + " (mod 2)");
        print_line("parity:     corners " + std::to_string(report.corner_permutation_parity) + ", edges " +
                   std::to_string(report.edge_permutation_parity));
        for (const auto& issue : report.issues) {
            print_line("issue:      " + issue);
        }
    }
    if (!report.reachable()) {
        result.code = ExitCode::InvalidState;
        result.message = "state is " + core::to_string(report.status);
    }
    return result;
}

CommandResult run_inspect(const Arguments& arguments, const Settings& settings) {
    CommandResult result;
    if (const auto unknown = arguments.unknown_flags(kInspectFlags); !unknown.empty()) {
        return usage_error(unknown, kInspectFlags);
    }
    std::string error;
    const auto input = resolve_state(arguments, settings, &error);
    if (!input.has_value()) {
        result.code = ExitCode::Usage;
        result.message = error;
        return result;
    }
    const auto report = core::validate(input->cube);
    if (settings.json_output) {
        json::Value document = core::describe(input->cube);
        document["net"] =
            report.valid() ? json::Value(core::render_net(core::to_facelet(input->cube))) : json::Value(nullptr);
        print_json(document);
    } else {
        print_line("state:  " + input->source);
        print_line("hex:    " + core::to_hex(input->cube));
        if (report.valid()) {
            print_line("net:");
            std::cout << core::render_net(core::to_facelet(input->cube));
        } else {
            print_line("net:    unavailable (invalid cubie state)");
            for (const auto& issue : report.issues) {
                print_line("issue:  " + issue);
            }
        }
        print_line("status: " + core::to_string(report.status));
    }
    return result;
}

CommandResult run_replay(const Arguments& arguments, const Settings& settings) {
    CommandResult result;
    if (const auto unknown = arguments.unknown_flags(kReplayFlags); !unknown.empty()) {
        return usage_error(unknown, kReplayFlags);
    }
    std::string error;
    auto input = resolve_state(arguments, settings, &error);
    if (!input.has_value()) {
        result.code = ExitCode::Usage;
        result.message = error;
        return result;
    }
    const std::string moves_text = arguments.value_or("--moves", "");
    if (moves_text.empty()) {
        result.code = ExitCode::Usage;
        result.message = "replay needs --moves \"...\"";
        return result;
    }
    const auto sequence = core::parse_move_sequence(moves_text, &error);
    if (!sequence.has_value()) {
        result.code = ExitCode::Usage;
        result.message = error;
        return result;
    }

    // Applying a move reduces orientation bytes modulo 3 or 2. Reject
    // malformed arrays before the first move can normalize an invalid input.
    if (!core::validate(input->cube).valid()) {
        result.code = ExitCode::InvalidState;
        result.message = "state is invalid";
        return result;
    }

    json::Value steps = json::Value::array();
    core::CubieCube cube = input->cube;
    bool ok = true;
    for (std::size_t i = 0; i < sequence->size(); ++i) {
        cube.apply((*sequence)[i]);
        json::Value step = json::Value::object();
        step["index"] = i;
        step["move"] = core::move_name((*sequence)[i]);
        step["hex"] = core::to_hex(cube);
        step["solved"] = cube.is_solved();
        steps.push(std::move(step));
        if (!settings.json_output && !settings.quiet) {
            print_line(std::string("step ") + std::to_string(i + 1) + ": " + core::move_name((*sequence)[i]));
            std::cout << core::render_net(core::to_facelet(cube));
        }
    }
    const bool solved = cube.is_solved();
    ok = solved;
    json::Value document = json::Value::object();
    document["moves"] = sequence->to_string();
    document["turns"] = static_cast<std::size_t>(sequence->size());
    document["final_hex"] = core::to_hex(cube);
    document["solved"] = solved;
    document["steps"] = std::move(steps);
    if (settings.json_output) {
        print_json(document);
    } else {
        print_line(std::string("final state: ") + (solved ? "solved" : "not solved"));
    }
    if (!ok) {
        result.code = ExitCode::Failure;
        result.message = "the sequence does not solve the state";
    }
    return result;
}

}  // namespace abyss::cli
