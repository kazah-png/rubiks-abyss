// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// Shared plumbing for the abyss command-line application: argument parsing,
// state input resolution, solver construction, output and exit codes.

#pragma once

#include <cstdint>
#include <iosfwd>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "abyss/algorithms/search.hpp"
#include "abyss/core/cubie.hpp"
#include "abyss/core/types.hpp"
#include "abyss/json.hpp"

namespace abyss::cli {

//! Process exit codes, documented in docs/development/cli.md.
enum class ExitCode : int {
    Success = 0,
    Failure = 1,       //!< the requested operation could not be completed
    Usage = 2,         //!< malformed command line
    InvalidState = 3,  //!< the supplied state is not a legal cube position
    Unsupported = 4,   //!< the request is outside the implemented scope
};

struct CommandResult {
    ExitCode code = ExitCode::Success;
    std::string message;  //!< error or status text for the caller
};

//! Order-preserving flag parser: `--flag value`, `--flag=value`, `--switch`.
class Arguments {
public:
    Arguments() = default;
    explicit Arguments(std::vector<std::string> tokens);

    [[nodiscard]] bool has(std::string_view flag) const;
    [[nodiscard]] std::optional<std::string> value(std::string_view flag) const;
    [[nodiscard]] std::string value_or(std::string_view flag, std::string fallback) const;
    [[nodiscard]] std::optional<std::int64_t> integer(std::string_view flag) const;
    [[nodiscard]] std::optional<double> real(std::string_view flag) const;
    //! Positional arguments (everything that is not a flag or a flag value).
    [[nodiscard]] const std::vector<std::string>& positional() const noexcept { return positional_; }
    [[nodiscard]] const std::vector<std::string>& tokens() const noexcept { return tokens_; }
    //! Flags that were supplied but are not in `known` (used to reject typos).
    [[nodiscard]] std::vector<std::string> unknown_flags(const std::vector<std::string_view>& known) const;

private:
    std::vector<std::string> tokens_;
    std::vector<std::string> positional_;
};

//! Global settings shared by every command.
struct Settings {
    std::string database_path;    //!< empty: commands that write default to ./data/abyss-research.db
    std::string table_cache_dir;  //!< empty: tables rebuilt in memory each run
    bool json_output = false;
    bool quiet = false;
};

//! Where a cube state came from; kept in records for traceability.
struct StateInput {
    core::CubieCube cube;
    std::string source;  //!< "argument" | "scramble" | "random" | "solved"
    std::string detail;  //!< the literal text that produced it
};

//! Resolves the state described by `--state`, `--scramble`, `--seed` or none.
std::optional<StateInput> resolve_state(const Arguments& arguments, const Settings& settings, std::string* error);

//! Parses a state specification: `solved`, `cx1:...`, 40-byte hex, 54 facelets, or `@file.json`.
std::optional<core::CubieCube> parse_state_specification(std::string_view text, std::string* error);

//! Constructs a solver by name; returns nullptr for unknown names.
std::unique_ptr<algorithms::Solver> make_solver(std::string_view name, const Settings& settings, std::string* error);

//! Names of every available solver, in a stable order.
std::vector<std::string> solver_names();

//! Default database path when none is provided.
std::string effective_database_path(const Settings& settings);

//! Output helpers.
void print_json(const json::Value& value);
void print_error(std::string_view message);
void print_line(std::string_view text);

//! Command entry points.
CommandResult run_solve(const Arguments&, const Settings&);
CommandResult run_scramble(const Arguments&, const Settings&);
CommandResult run_validate(const Arguments&, const Settings&);
CommandResult run_inspect(const Arguments&, const Settings&);
CommandResult run_replay(const Arguments&, const Settings&);
CommandResult run_benchmark(const Arguments&, const Settings&);
CommandResult run_experiment(const Arguments&, const Settings&);
CommandResult run_analyze(const Arguments&, const Settings&);
CommandResult run_export(const Arguments&, const Settings&);
CommandResult run_version(const Arguments&, const Settings&);
CommandResult run_discover(const Arguments&, const Settings&);

//! Prints the top-level help text.
void print_usage(std::ostream& out);

}  // namespace abyss::cli
