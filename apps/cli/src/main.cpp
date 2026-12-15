// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// `abyss` - the command-line front end.
//
// Exit codes (see docs/development/cli.md):
//   0 success, 1 the operation failed, 2 malformed command line,
//   3 the supplied state is not a legal cube position, 4 unsupported request.

#include <iostream>
#include <string>
#include <vector>

#include "abyss/cli/cli.hpp"

namespace {

struct Parsed {
    std::string command;
    abyss::cli::Settings settings;
    abyss::cli::Arguments arguments;
};

Parsed parse(int argc, char** argv) {
    Parsed parsed;
    std::vector<std::string> tokens;
    for (int i = 1; i < argc; ++i) {
        const std::string token = argv[i];
        if (token == "--json") {
            parsed.settings.json_output = true;
            continue;
        }
        if (token == "--quiet") {
            parsed.settings.quiet = true;
            continue;
        }
        if (token == "--db" && i + 1 < argc) {
            parsed.settings.database_path = argv[++i];
            continue;
        }
        if (token.rfind("--db=", 0) == 0) {
            parsed.settings.database_path = token.substr(5);
            continue;
        }
        if (token == "--cache-dir" && i + 1 < argc) {
            parsed.settings.table_cache_dir = argv[++i];
            continue;
        }
        if (token.rfind("--cache-dir=", 0) == 0) {
            parsed.settings.table_cache_dir = token.substr(12);
            continue;
        }
        tokens.push_back(token);
    }
    if (!tokens.empty()) {
        parsed.command = tokens.front();
        tokens.erase(tokens.begin());
    }
    parsed.arguments = abyss::cli::Arguments(std::move(tokens));
    return parsed;
}

}  // namespace

int main(int argc, char** argv) {
    using abyss::cli::CommandResult;
    using abyss::cli::ExitCode;

    Parsed parsed = parse(argc, argv);

    if (parsed.command.empty() || parsed.command == "help" || parsed.command == "--help" || parsed.command == "-h") {
        abyss::cli::print_usage(std::cout);
        return parsed.command.empty() ? static_cast<int>(ExitCode::Usage) : static_cast<int>(ExitCode::Success);
    }

    CommandResult result;
    const std::string& command = parsed.command;
    if (command == "solve") {
        result = abyss::cli::run_solve(parsed.arguments, parsed.settings);
    } else if (command == "scramble") {
        result = abyss::cli::run_scramble(parsed.arguments, parsed.settings);
    } else if (command == "validate") {
        result = abyss::cli::run_validate(parsed.arguments, parsed.settings);
    } else if (command == "inspect") {
        result = abyss::cli::run_inspect(parsed.arguments, parsed.settings);
    } else if (command == "replay") {
        result = abyss::cli::run_replay(parsed.arguments, parsed.settings);
    } else if (command == "benchmark") {
        result = abyss::cli::run_benchmark(parsed.arguments, parsed.settings);
    } else if (command == "experiment") {
        result = abyss::cli::run_experiment(parsed.arguments, parsed.settings);
    } else if (command == "analyze") {
        result = abyss::cli::run_analyze(parsed.arguments, parsed.settings);
    } else if (command == "export") {
        result = abyss::cli::run_export(parsed.arguments, parsed.settings);
    } else if (command == "discover") {
        result = abyss::cli::run_discover(parsed.arguments, parsed.settings);
    } else if (command == "version" || command == "--version") {
        result = abyss::cli::run_version(parsed.arguments, parsed.settings);
    } else {
        abyss::cli::print_error("unknown command '" + command + "'");
        abyss::cli::print_usage(std::cerr);
        return static_cast<int>(ExitCode::Usage);
    }

    if (!result.message.empty()) {
        abyss::cli::print_error(result.message);
    }
    return static_cast<int>(result.code);
}
