// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors

#include "abyss/cli/cli.hpp"

#include <algorithm>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

#include "abyss/algorithms/astar.hpp"
#include "abyss/algorithms/bfs.hpp"
#include "abyss/algorithms/heuristics.hpp"
#include "abyss/algorithms/ida_star.hpp"
#include "abyss/algorithms/kociemba/solver.hpp"
#include "abyss/algorithms/uninformed.hpp"
#include "abyss/core/facelet.hpp"
#include "abyss/core/rng.hpp"
#include "abyss/core/scramble.hpp"
#include "abyss/core/serialization.hpp"
#include "abyss/core/validation.hpp"

namespace abyss::cli {
namespace {

bool looks_like_flag(const std::string& token) {
    return token.size() > 2 && token.rfind("--", 0) == 0;
}

std::optional<std::string> read_file(const std::string& path, std::string* error) {
    std::ifstream stream(path, std::ios::binary);
    if (!stream) {
        if (error != nullptr) {
            *error = "cannot open file '" + path + "'";
        }
        return std::nullopt;
    }
    std::ostringstream buffer;
    buffer << stream.rdbuf();
    return buffer.str();
}

std::optional<core::CubieCube> from_json_file(const std::string& path, std::string* error) {
    const auto text = read_file(path, error);
    if (!text.has_value()) {
        return std::nullopt;
    }
    const auto document = json::Value::parse(*text, error);
    if (!document.has_value()) {
        return std::nullopt;
    }
    if (document->find("cp") != nullptr) {
        return core::from_json(*document, error);
    }
    if (const auto* hex = document->find("hex"); hex != nullptr) {
        return core::from_hex(hex->as_string_or(""), error);
    }
    const auto moves = document->string_at("scramble", document->string_at("moves"));
    if (!moves.empty()) {
        const auto sequence = core::parse_move_sequence(moves, error);
        if (!sequence.has_value()) {
            return std::nullopt;
        }
        return core::from_moves(*sequence);
    }
    if (error != nullptr) {
        *error = "JSON file contains no cube state ('cp'), 'hex' or 'scramble' field";
    }
    return std::nullopt;
}

}  // namespace

Arguments::Arguments(std::vector<std::string> tokens) : tokens_(std::move(tokens)) {
    for (std::size_t i = 0; i < tokens_.size(); ++i) {
        const std::string& token = tokens_[i];
        if (looks_like_flag(token)) {
            // Skip the value of "--flag value" form; "--flag=value" carries its own.
            if (token.find('=') == std::string::npos && i + 1 < tokens_.size() && !looks_like_flag(tokens_[i + 1])) {
                ++i;
            }
            continue;
        }
        positional_.push_back(token);
    }
}

bool Arguments::has(std::string_view flag) const {
    return std::any_of(tokens_.begin(), tokens_.end(), [&](const std::string& token) {
        return token == flag || token.rfind(std::string(flag) + "=", 0) == 0;
    });
}

std::optional<std::string> Arguments::value(std::string_view flag) const {
    const std::string key(flag);
    for (std::size_t i = 0; i < tokens_.size(); ++i) {
        if (tokens_[i] == key) {
            if (i + 1 >= tokens_.size() || looks_like_flag(tokens_[i + 1])) {
                return std::string();  // flag present without a usable value
            }
            return tokens_[i + 1];
        }
        if (tokens_[i].rfind(key + "=", 0) == 0) {
            return tokens_[i].substr(key.size() + 1);
        }
    }
    return std::nullopt;
}

std::string Arguments::value_or(std::string_view flag, std::string fallback) const {
    const auto found = value(flag);
    return found.has_value() && !found->empty() ? *found : std::move(fallback);
}

std::optional<std::int64_t> Arguments::integer(std::string_view flag) const {
    const auto text = value(flag);
    if (!text.has_value() || text->empty()) {
        return std::nullopt;
    }
    try {
        return std::stoll(*text);
    } catch (const std::exception&) {
        return std::nullopt;
    }
}

std::optional<double> Arguments::real(std::string_view flag) const {
    const auto text = value(flag);
    if (!text.has_value() || text->empty()) {
        return std::nullopt;
    }
    try {
        return std::stod(*text);
    } catch (const std::exception&) {
        return std::nullopt;
    }
}

std::vector<std::string> Arguments::unknown_flags(const std::vector<std::string_view>& known) const {
    std::vector<std::string> unknown;
    for (std::size_t i = 0; i < tokens_.size(); ++i) {
        const std::string& token = tokens_[i];
        if (!looks_like_flag(token)) {
            continue;
        }
        const std::string name = token.substr(0, token.find('='));
        const bool is_known =
            std::any_of(known.begin(), known.end(), [&](std::string_view candidate) { return candidate == name; });
        if (!is_known) {
            unknown.push_back(name);
        }
        (void)i;
    }
    return unknown;
}

std::optional<core::CubieCube> parse_state_specification(std::string_view text, std::string* error) {
    std::string trimmed(text);
    while (!trimmed.empty() && (trimmed.front() == ' ' || trimmed.front() == '\n')) {
        trimmed.erase(trimmed.begin());
    }
    while (!trimmed.empty() && (trimmed.back() == ' ' || trimmed.back() == '\n' || trimmed.back() == '\r')) {
        trimmed.pop_back();
    }
    if (trimmed.empty()) {
        if (error != nullptr) {
            *error = "empty state specification";
        }
        return std::nullopt;
    }
    if (trimmed == "solved") {
        return core::CubieCube::solved();
    }
    if (trimmed.rfind("moves:", 0) == 0) {
        const auto sequence = core::parse_move_sequence(std::string_view(trimmed).substr(6), error);
        if (!sequence.has_value()) {
            return std::nullopt;
        }
        return core::from_moves(*sequence);
    }
    if (trimmed.rfind("cx1:", 0) == 0) {
        return core::from_hex(trimmed, error);
    }
    if (trimmed.front() == '@') {
        return from_json_file(trimmed.substr(1), error);
    }
    if (trimmed.size() == 80 && trimmed.find_first_not_of("0123456789abcdefABCDEF") == std::string::npos) {
        return core::from_hex("cx1:" + trimmed, error);
    }
    if (trimmed.size() == 54) {
        const auto facelets = core::parse_facelet_string(trimmed, error);
        if (!facelets.has_value()) {
            return std::nullopt;
        }
        return core::to_cubie(*facelets, error);
    }
    if (error != nullptr) {
        *error =
            "unrecognised state: expected 'solved', 54 facelet letters, 'cx1:<hex>', 80 hex digits, "
            "'moves:<sequence>' or '@<file.json>'";
    }
    return std::nullopt;
}

std::optional<StateInput> resolve_state(const Arguments& arguments, const Settings& settings, std::string* error) {
    (void)settings;
    if (const auto spec = arguments.value("--state"); spec.has_value()) {
        const auto cube = parse_state_specification(*spec, error);
        if (!cube.has_value()) {
            return std::nullopt;
        }
        return StateInput{*cube, "argument", *spec};
    }
    if (const auto scramble = arguments.value("--scramble"); scramble.has_value()) {
        const auto sequence = core::parse_move_sequence(*scramble, error);
        if (!sequence.has_value()) {
            return std::nullopt;
        }
        return StateInput{core::from_moves(*sequence), "scramble", *scramble};
    }
    if (const auto seed = arguments.value("--seed"); seed.has_value()) {
        core::Random rng = core::Random::from_string(*seed);
        return StateInput{core::random_state(rng), "random", "seed:" + *seed};
    }
    if (error != nullptr) {
        *error = "no state given: use --state, --scramble or --seed";
    }
    return std::nullopt;
}

std::vector<std::string> solver_names() {
    return {"kociemba", "ida-star", "astar", "bidirectional", "bfs", "iddfs", "dfs"};
}

std::unique_ptr<algorithms::Solver> make_solver(std::string_view name, const Settings& settings, std::string* error) {
    if (name == "kociemba" || name == "kociemba-two-phase") {
        algorithms::KociembaSolver::Config config;
        config.table_cache_dir = settings.table_cache_dir;
        return std::make_unique<algorithms::KociembaSolver>(config);
    }
    if (name == "ida-star" || name == "ida*") {
        return std::make_unique<algorithms::IDAStarSolver>(algorithms::default_heuristic(settings.table_cache_dir), 12);
    }
    if (name == "astar" || name == "a*") {
        return std::make_unique<algorithms::AStarSolver>(algorithms::default_heuristic(settings.table_cache_dir));
    }
    if (name == "bidirectional") {
        return std::make_unique<algorithms::BidirectionalSolver>();
    }
    if (name == "bfs") {
        return std::make_unique<algorithms::BreadthFirstSolver>();
    }
    if (name == "iddfs") {
        return std::make_unique<algorithms::IterativeDeepeningSolver>(9);
    }
    if (name == "dfs") {
        return std::make_unique<algorithms::DepthFirstSolver>(10);
    }
    if (error != nullptr) {
        *error = "unknown algorithm '" + std::string(name) +
                 "'; known: kociemba, ida-star, astar, bidirectional, "
                 "bfs, iddfs, dfs";
    }
    return nullptr;
}

std::string effective_database_path(const Settings& settings) {
    return settings.database_path.empty() ? "data/abyss-research.db" : settings.database_path;
}

void print_json(const json::Value& value) {
    std::cout << value.dump(2) << '\n';
}
void print_error(std::string_view message) {
    std::cerr << "abyss: " << message << '\n';
}
void print_line(std::string_view text) {
    std::cout << text << '\n';
}

void print_usage(std::ostream& out) {
    out << "Rubik's Abyss " << "0.1.0" << " - computational research platform for the 3x3x3 cube\n\n"
        << "usage: abyss <command> [options]\n\n"
        << "commands:\n"
        << "  solve       solve a cube state with a chosen algorithm\n"
        << "  scramble    generate a random-move scramble or a uniform random state\n"
        << "  validate    classify a state (invalid / unreachable / reachable / solved)\n"
        << "  inspect     print a structural report and a net rendering of a state\n"
        << "  replay      replay a move sequence, verifying every step\n"
        << "  benchmark   run a reproducible batch of solves across algorithms\n"
        << "  experiment  run a declarative experiment file and record the results\n"
        << "  discover    run the automated hypothesis-testing workflow\n"
        << "  analyze     aggregate the experiment database\n"
        << "  export      export database records as JSON or CSV\n"
        << "  version     print version, build and environment information\n\n"
        << "global options:\n"
        << "  --db <path>        experiment database (default data/abyss-research.db)\n"
        << "  --cache-dir <path> table cache directory for the two-phase solver\n"
        << "  --json             machine-readable output\n"
        << "  --quiet            suppress progress output\n\n"
        << "examples:\n"
        << "  abyss scramble --length 25 --seed demo\n"
        << "  abyss solve --scramble \"R U R' U'\" --algorithm kociemba --json\n"
        << "  abyss benchmark --algorithm kociemba --states 25 --seed bench-1 --db runs.db\n"
        << "  abyss analyze --db runs.db --json\n";
}

}  // namespace abyss::cli
