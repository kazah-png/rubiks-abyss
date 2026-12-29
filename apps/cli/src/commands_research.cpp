// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <numeric>
#include <optional>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "abyss/algorithms/heuristics.hpp"
#include "abyss/cli/cli.hpp"
#include "abyss/core/scramble.hpp"
#include "abyss/core/serialization.hpp"
#include "abyss/data/database.hpp"
#include "abyss/data/records.hpp"
#include "abyss/discovery/discovery.hpp"

namespace abyss::cli {
namespace {

const std::vector<std::string_view> kBenchmarkFlags = {"--algorithm",
                                                       "--algorithms",
                                                       "--states",
                                                       "--seed",
                                                       "--distribution",
                                                       "--scramble-length",
                                                       "--max-depth",
                                                       "--max-nodes",
                                                       "--max-seconds",
                                                       "--metric",
                                                       "--csv",
                                                       "--json",
                                                       "--db",
                                                       "--record",
                                                       "--cache-dir",
                                                       "--quiet"};

const std::vector<std::string_view> kExperimentFlags = {
    "--config", "--db", "--json", "--seed", "--quiet", "--cache-dir"};

const std::vector<std::string_view> kAnalyzeFlags = {"--db", "--json", "--quiet"};

const std::vector<std::string_view> kExportFlags = {"--db", "--table", "--format", "--out", "--json", "--quiet"};

const std::vector<std::string_view> kDiscoverFlags = {
    "--hypothesis", "--samples", "--candidates", "--json", "--db", "--seed", "--quiet", "--cache-dir"};

// Reject accidental self-overwrite before opening the export destination.
// A database can be reached through a different spelling, symlink or hard
// link, and SQLite may keep live state outside the main file. Check both
// the supplied and resolved database names, even for absent sidecars.
bool export_aliases_database(const std::string& output, const std::string& database) {
    namespace fs = std::filesystem;
    if (database == ":memory:" || database.empty()) {
        return false;
    }
    const fs::path destination = fs::absolute(fs::path(output));
    const fs::path resolved_destination = fs::weakly_canonical(destination);
    const bool destination_exists = fs::exists(destination);
    // weakly_canonical cannot resolve a dangling link to an absent
    // sidecar. Do not follow such an output link on creation.
    if (!destination_exists && fs::is_symlink(fs::symlink_status(destination))) {
        throw std::runtime_error("export output is a dangling symbolic link");
    }
    const fs::path supplied = fs::absolute(fs::path(database));
    const fs::path resolved = fs::weakly_canonical(supplied);
    for (const auto& base : {supplied, resolved}) {
        for (const auto* suffix : {"", "-wal", "-shm", "-journal"}) {
            auto protected_path = base;
            protected_path += suffix;
            if (resolved_destination == fs::weakly_canonical(protected_path) ||
                (destination_exists && fs::exists(protected_path) && fs::equivalent(destination, protected_path))) {
                return true;
            }
        }
    }
    return false;
}

// A file export is published only after a complete staged write and close.
// The checks are deliberately best-effort filesystem observations, not a
// lock against concurrent or adversarial path modifications.
struct ExportDestination {
    std::uintmax_t size;
    std::filesystem::file_time_type modified;
    std::filesystem::perms permissions;

    bool operator==(const ExportDestination&) const = default;
};

std::optional<ExportDestination> inspect_export_destination(const std::filesystem::path& path) {
    namespace fs = std::filesystem;
    const auto status = fs::symlink_status(path);
    if (status.type() == fs::file_type::not_found) {
        return std::nullopt;
    }
    if (!fs::is_regular_file(status)) {
        throw std::runtime_error("export output must be an ordinary file, not a link or other special entry");
    }
    const auto permissions = status.permissions();
    constexpr auto writable = fs::perms::owner_write | fs::perms::group_write | fs::perms::others_write;
    if ((permissions & writable) == fs::perms::none) {
        throw std::runtime_error("export output is read-only");
    }
    return ExportDestination{fs::file_size(path), fs::last_write_time(path), permissions};
}

class ExportStage {
public:
    explicit ExportStage(const std::filesystem::path& parent) {
        namespace fs = std::filesystem;
        std::random_device random;
        for (int attempt = 0; attempt < 32; ++attempt) {
            const auto candidate =
                parent / (".abyss-export-" + std::to_string(random()) + "-" + std::to_string(random()));
            if (fs::create_directory(candidate)) {
                directory_ = candidate;
                break;
            }
        }
        if (directory_.empty()) {
            throw std::runtime_error("cannot reserve export staging directory");
        }
#if !defined(_WIN32)
        // The temporary name is reserved atomically; restrict traversal
        // before any payload is placed in the directory.
        std::error_code error;
        fs::permissions(directory_, fs::perms::owner_all, fs::perm_options::replace, error);
        if (error) {
            std::error_code ignored;
            fs::remove(directory_, ignored);
            throw std::runtime_error("cannot protect export staging directory: " + error.message());
        }
#endif
    }

    ExportStage(const ExportStage&) = delete;
    ExportStage& operator=(const ExportStage&) = delete;

    ~ExportStage() {
        // Never recursively delete an unexpected file or directory.
        std::error_code ignored;
        std::filesystem::remove(file(), ignored);
        std::filesystem::remove(directory_, ignored);
    }

    [[nodiscard]] std::filesystem::path file() const { return directory_ / "payload"; }

private:
    std::filesystem::path directory_;
};

void publish_export(const std::string& output, const std::string& database, const std::string& payload) {
    namespace fs = std::filesystem;
    const auto requested = fs::absolute(fs::path(output));
    const auto parent = fs::canonical(requested.parent_path());
    const auto destination = parent / requested.filename();
    const auto prior = inspect_export_destination(destination);
    ExportStage stage(parent);
    {
        std::ofstream file(stage.file(), std::ios::binary | std::ios::trunc);
        if (!file) {
            throw std::runtime_error("cannot stage export for '" + output + "'");
        }
        file << payload;
        file.close();
        if (!file) {
            throw std::runtime_error("cannot finish staging export for '" + output + "'");
        }
    }
    if (!fs::is_regular_file(fs::symlink_status(stage.file())) || fs::file_size(stage.file()) != payload.size()) {
        throw std::runtime_error("staged export does not have the expected file size");
    }
    if (prior.has_value()) {
        // Preserve the ordinary permission bits, not setuid/setgid/sticky
        // bits or ownership/ACLs of the replaced directory entry.
        constexpr auto ordinary = fs::perms::owner_all | fs::perms::group_all | fs::perms::others_all;
        fs::permissions(stage.file(), prior->permissions & ordinary, fs::perm_options::replace);
    }
    if (fs::canonical(requested.parent_path()) != parent || inspect_export_destination(destination) != prior) {
        throw std::runtime_error("export destination changed during staging");
    }
    if (export_aliases_database(output, database) || export_aliases_database(destination.string(), database)) {
        throw std::runtime_error("export output is the source database or one of its sidecar files");
    }
    // Same filesystem, with no remove-then-rename fallback. If replacement
    // fails, leave the prior directory entry alone and clean up the stage.
    fs::rename(stage.file(), destination);
}

struct BatchOutcome {
    std::string algorithm;
    std::vector<double> lengths;
    std::vector<double> seconds;
    std::vector<double> nodes;
    std::size_t verified = 0;
    std::size_t failed = 0;
    std::vector<data::SolveRecord> records;
};

std::vector<std::string> split_list(const std::string& text) {
    std::vector<std::string> parts;
    std::string current;
    for (const char c : text) {
        if (c == ',') {
            if (!current.empty()) {
                parts.push_back(current);
            }
            current.clear();
        } else if (c != ' ') {
            current.push_back(c);
        }
    }
    if (!current.empty()) {
        parts.push_back(current);
    }
    return parts;
}

double percentile(std::vector<double> values, double fraction) {
    if (values.empty()) {
        return 0.0;
    }
    std::sort(values.begin(), values.end());
    const double index = fraction * static_cast<double>(values.size() - 1);
    const auto lower = static_cast<std::size_t>(index);
    const auto upper = std::min(lower + 1, values.size() - 1);
    const double weight = index - static_cast<double>(lower);
    return values[lower] * (1.0 - weight) + values[upper] * weight;
}

json::Value summarise(const BatchOutcome& outcome) {
    json::Value value = json::Value::object();
    value["algorithm"] = outcome.algorithm;
    value["runs"] = static_cast<std::size_t>(outcome.lengths.size() + outcome.failed);
    value["verified"] = outcome.verified;
    value["failed"] = outcome.failed;
    if (!outcome.lengths.empty()) {
        const double mean_length = std::accumulate(outcome.lengths.begin(), outcome.lengths.end(), 0.0) /
                                   static_cast<double>(outcome.lengths.size());
        const double mean_seconds = std::accumulate(outcome.seconds.begin(), outcome.seconds.end(), 0.0) /
                                    static_cast<double>(outcome.seconds.size());
        value["mean_length"] = mean_length;
        value["min_length"] = *std::min_element(outcome.lengths.begin(), outcome.lengths.end());
        value["max_length"] = *std::max_element(outcome.lengths.begin(), outcome.lengths.end());
        value["median_length"] = percentile(outcome.lengths, 0.5);
        value["mean_seconds"] = mean_seconds;
        value["p95_seconds"] = percentile(outcome.seconds, 0.95);
        value["total_seconds"] = std::accumulate(outcome.seconds.begin(), outcome.seconds.end(), 0.0);
        value["mean_nodes"] = std::accumulate(outcome.nodes.begin(), outcome.nodes.end(), 0.0) /
                              static_cast<double>(outcome.nodes.size());
    }
    return value;
}

CommandResult usage_error(const std::vector<std::string>& unknown, const std::vector<std::string_view>& known) {
    CommandResult result;
    result.code = ExitCode::Usage;
    result.message = unknown.empty() ? "invalid arguments" : "unknown option '" + unknown.front() + "'";
    if (unknown.empty()) {
        result.message += "; accepted options:";
        for (const auto flag : known) {
            result.message += " " + std::string(flag);
        }
    }
    return result;
}

core::CubieCube sample_state(core::Random& rng, const std::string& distribution, std::size_t scramble_length) {
    if (distribution == "scramble" || distribution == "random-move") {
        return core::from_moves(core::random_move_scramble(rng, scramble_length));
    }
    return core::random_state(rng);
}

}  // namespace

CommandResult run_benchmark(const Arguments& arguments, const Settings& settings) {
    CommandResult result;
    if (const auto unknown = arguments.unknown_flags(kBenchmarkFlags); !unknown.empty()) {
        return usage_error(unknown, kBenchmarkFlags);
    }
    const std::string seed = arguments.value_or("--seed", "benchmark-default");
    const auto states = arguments.integer("--states").value_or(20);
    if (states <= 0) {
        result.code = ExitCode::Usage;
        result.message = "--states must be positive";
        return result;
    }
    std::vector<std::string> algorithms = split_list(arguments.value_or("--algorithm", "kociemba"));
    if (const auto list = arguments.value("--algorithms"); list.has_value()) {
        algorithms = split_list(*list);
    }
    const std::string distribution = arguments.value_or("--distribution", "uniform");
    const auto scramble_length = static_cast<std::size_t>(arguments.integer("--scramble-length").value_or(25));
    const auto metric = core::parse_metric(arguments.value_or("--metric", "HTM"));
    if (!metric.has_value()) {
        result.code = ExitCode::Usage;
        result.message = "unknown metric";
        return result;
    }

    algorithms::SolveOptions options;
    options.max_depth = static_cast<std::uint32_t>(arguments.integer("--max-depth").value_or(24));
    options.max_nodes = static_cast<std::uint64_t>(arguments.integer("--max-nodes").value_or(0));
    options.max_seconds = arguments.real("--max-seconds").value_or(0.0);

    // One state distribution shared by every algorithm: comparisons are only
    // meaningful when the problems are identical.
    core::Random rng = core::Random::from_string(seed);
    std::vector<core::CubieCube> problem;
    problem.reserve(static_cast<std::size_t>(states));
    for (std::int64_t i = 0; i < states; ++i) {
        problem.push_back(sample_state(rng, distribution, scramble_length));
    }

    const std::string experiment_id = data::new_experiment_id();
    const std::string started = data::utc_timestamp();
    std::vector<BatchOutcome> outcomes;

    for (const auto& algorithm : algorithms) {
        std::string error;
        auto solver = make_solver(algorithm, settings, &error);
        if (!solver) {
            result.code = ExitCode::Usage;
            result.message = error;
            return result;
        }
        if (!settings.quiet && !settings.json_output) {
            print_line("benchmarking " + algorithm + " on " + std::to_string(states) + " states (" + distribution +
                       ")");
        }
        BatchOutcome outcome;
        outcome.algorithm = algorithm;
        for (std::size_t index = 0; index < problem.size(); ++index) {
            const auto& state = problem[index];
            const algorithms::Solution solution = solver->solve(state, options);
            data::SolveRecord record = data::make_solve_record(experiment_id, state, solution);
            record.algorithm = algorithm;
            record.metric = core::metric_name(*metric);
            record.experiment_id = experiment_id;
            outcome.records.push_back(record);
            if (solution.solved() && record.verified) {
                ++outcome.verified;
                outcome.lengths.push_back(static_cast<double>(core::sequence_cost(solution.moves, *metric)));
                outcome.seconds.push_back(solution.stats.elapsed_seconds);
                outcome.nodes.push_back(static_cast<double>(solution.stats.nodes_expanded));
            } else {
                ++outcome.failed;
            }
        }
        outcomes.push_back(std::move(outcome));
    }

    json::Value report = json::Value::object();
    report["experiment_id"] = experiment_id;
    report["seed"] = seed;
    report["distribution"] = distribution;
    report["states"] = static_cast<std::size_t>(states);
    report["scramble_length"] = scramble_length;
    report["metric"] = core::metric_name(*metric);
    report["started_at"] = started;
    report["software_version"] = data::software_version();
    report["environment"] = data::environment_description();
    json::Value rows = json::Value::array();
    for (const auto& outcome : outcomes) {
        rows.push(summarise(outcome));
    }
    report["results"] = std::move(rows);

    if (settings.json_output) {
        print_json(report);
    } else {
        print_line("algorithm                runs  verified  mean  median  max   mean s   p95 s");
        for (const auto& outcome : outcomes) {
            const auto summary = summarise(outcome);
            std::ostringstream line;
            line << std::left << std::setw(24) << outcome.algorithm << std::right << std::setw(5)
                 << summary.int_at("runs") << std::setw(10) << summary.int_at("verified") << std::setw(6) << std::fixed
                 << std::setprecision(2) << summary.number_at("mean_length") << std::setw(8)
                 << summary.number_at("median_length") << std::setw(5) << summary.int_at("max_length") << std::setw(9)
                 << summary.number_at("mean_seconds") << std::setw(8) << summary.number_at("p95_seconds");
            print_line(line.str());
        }
        print_line("every reported solution was re-applied to its start state and verified");
    }

    if (const auto csv_path = arguments.value("--csv"); csv_path.has_value() && !csv_path->empty()) {
        std::vector<data::SolveRecord> all;
        for (const auto& outcome : outcomes) {
            all.insert(all.end(), outcome.records.begin(), outcome.records.end());
        }
        std::ofstream file(*csv_path, std::ios::binary | std::ios::trunc);
        if (!file) {
            result.code = ExitCode::Failure;
            result.message = "cannot write CSV file '" + *csv_path + "'";
            return result;
        }
        file << data::to_csv(all);
    }

    if (arguments.has("--record") || arguments.has("--db") || !settings.database_path.empty()) {
        try {
            data::Database database = data::Database::open(effective_database_path(settings));
            for (const auto& outcome : outcomes) {
                data::Experiment record;
                record.id = experiment_id + "-" + outcome.algorithm;
                record.name = "benchmark-" + outcome.algorithm;
                record.kind = "benchmark";
                record.algorithm = outcome.algorithm;
                record.metric = core::metric_name(*metric);
                record.seed = seed;
                record.software_version = data::software_version();
                record.environment = data::environment_description();
                record.started_at = started;
                record.duration_seconds = std::accumulate(outcome.seconds.begin(), outcome.seconds.end(), 0.0);
                record.status = outcome.failed == 0 ? "complete" : "partial";
                record.config["distribution"] = distribution;
                record.config["states"] = static_cast<std::size_t>(states);
                record.config["scramble_length"] = scramble_length;
                record.config["max_depth"] = static_cast<std::size_t>(options.max_depth);
                record.result = summarise(outcome);
                database.record(record);
                for (auto solve : outcome.records) {
                    solve.experiment_id = record.id;
                    database.record(solve);
                }
            }
            if (!settings.quiet && !settings.json_output) {
                print_line("recorded:  " + database.path());
            }
        } catch (const std::exception& exception) {
            result.code = ExitCode::Failure;
            result.message = std::string("could not record the benchmark: ") + exception.what();
            return result;
        }
    }

    const bool any_failure =
        std::any_of(outcomes.begin(), outcomes.end(), [](const BatchOutcome& outcome) { return outcome.failed > 0; });
    if (any_failure) {
        result.code = ExitCode::Failure;
        result.message = "some runs did not produce a verified solution";
    }
    return result;
}

CommandResult run_experiment(const Arguments& arguments, const Settings& settings) {
    CommandResult result;
    if (const auto unknown = arguments.unknown_flags(kExperimentFlags); !unknown.empty()) {
        return usage_error(unknown, kExperimentFlags);
    }
    const std::string subcommand = arguments.positional().empty() ? "run" : arguments.positional().front();

    if (subcommand == "list") {
        try {
            data::Database database = data::Database::open(effective_database_path(settings));
            const auto records = database.experiments(100);
            if (settings.json_output) {
                json::Value list = json::Value::array();
                for (const auto& record : records) {
                    list.push(record.to_json());
                }
                print_json(list);
            } else {
                print_line("id                             kind        algorithm               status    duration");
                for (const auto& record : records) {
                    std::ostringstream line;
                    line << std::left << std::setw(31) << record.id << std::setw(12) << record.kind << std::setw(24)
                         << record.algorithm << std::setw(10) << record.status << std::fixed << std::setprecision(2)
                         << record.duration_seconds << " s";
                    print_line(line.str());
                }
                print_line(std::to_string(records.size()) + " experiment(s) in " + database.path());
            }
        } catch (const std::exception& exception) {
            result.code = ExitCode::Failure;
            result.message = exception.what();
        }
        return result;
    }

    if (subcommand != "run") {
        result.code = ExitCode::Usage;
        result.message = "experiment subcommands: run --config <file.json>, list";
        return result;
    }

    const auto config_path = arguments.value("--config");
    if (!config_path.has_value() || config_path->empty()) {
        result.code = ExitCode::Usage;
        result.message = "experiment run needs --config <file.json>";
        return result;
    }
    std::ifstream stream(*config_path, std::ios::binary);
    if (!stream) {
        result.code = ExitCode::Usage;
        result.message = "cannot open config '" + *config_path + "'";
        return result;
    }
    std::ostringstream buffer;
    buffer << stream.rdbuf();
    std::string error;
    const auto config = json::Value::parse(buffer.str(), &error);
    if (!config.has_value()) {
        result.code = ExitCode::Usage;
        result.message = "invalid experiment config: " + error;
        return result;
    }

    // Translate the declarative config into the same machinery the benchmark uses.
    Arguments translated;
    std::vector<std::string> tokens;
    tokens.emplace_back("--algorithm");
    tokens.push_back(config->string_at("algorithm", "kociemba"));
    tokens.emplace_back("--states");
    tokens.push_back(std::to_string(config->int_at("states", 20)));
    tokens.emplace_back("--seed");
    tokens.push_back(arguments.value_or("--seed", config->string_at("seed", "experiment")));
    tokens.emplace_back("--distribution");
    tokens.push_back(config->string_at("distribution", "uniform"));
    tokens.emplace_back("--metric");
    tokens.push_back(config->string_at("metric", "HTM"));
    if (config->find("scramble_length") != nullptr) {
        tokens.emplace_back("--scramble-length");
        tokens.push_back(std::to_string(config->int_at("scramble_length", 25)));
    }
    if (config->find("max_depth") != nullptr) {
        tokens.emplace_back("--max-depth");
        tokens.push_back(std::to_string(config->int_at("max_depth", 24)));
    }
    if (config->find("max_seconds") != nullptr) {
        tokens.emplace_back("--max-seconds");
        tokens.push_back(std::to_string(config->number_at("max_seconds", 0.0)));
    }
    tokens.emplace_back("--record");
    if (settings.json_output) {
        tokens.emplace_back("--json");
    }
    translated = Arguments(std::move(tokens));

    Settings experiment_settings = settings;
    experiment_settings.database_path = effective_database_path(settings);
    result = run_benchmark(translated, experiment_settings);
    if (result.code == ExitCode::Success && !settings.json_output) {
        print_line("experiment '" + config->string_at("name", std::string("unnamed")) + "' recorded from " +
                   *config_path);
    }
    return result;
}

CommandResult run_analyze(const Arguments& arguments, const Settings& settings) {
    CommandResult result;
    if (const auto unknown = arguments.unknown_flags(kAnalyzeFlags); !unknown.empty()) {
        return usage_error(unknown, kAnalyzeFlags);
    }
    try {
        data::Database database = data::Database::open(effective_database_path(settings));
        const json::Value summary = database.summary();
        if (settings.json_output) {
            print_json(summary);
            return result;
        }
        print_line("database:   " + database.path());
        print_line("schema:     v" + std::to_string(summary.int_at("schema_version")));
        print_line("experiments: " + std::to_string(summary.int_at("experiments")));
        print_line("solves:      " + std::to_string(summary.int_at("solves")));
        print_line("states:      " + std::to_string(summary.int_at("states")));
        const auto* rows = summary.find("algorithms");
        if (rows != nullptr && rows->size() > 0) {
            print_line("");
            print_line("algorithm                 runs   mean len median len  min  max   mean s  median s   verified");
            for (const auto& row : rows->items()) {
                std::ostringstream line;
                line << std::left << std::setw(25) << row.string_at("algorithm") << std::right << std::setw(5)
                     << row.int_at("runs") << std::setw(10) << std::fixed << std::setprecision(2)
                     << row.number_at("mean_length") << std::setw(11) << row.number_at("median_length") << std::setw(5)
                     << row.int_at("min_length") << std::setw(5) << row.int_at("max_length") << std::setw(10)
                     << row.number_at("mean_seconds") << std::setw(10) << row.number_at("median_seconds")
                     << std::setw(10) << row.int_at("verified");
                print_line(line.str());
            }
        }
    } catch (const std::exception& exception) {
        result.code = ExitCode::Failure;
        result.message = exception.what();
    }
    return result;
}

CommandResult run_export(const Arguments& arguments, const Settings& settings) {
    CommandResult result;
    if (const auto unknown = arguments.unknown_flags(kExportFlags); !unknown.empty()) {
        return usage_error(unknown, kExportFlags);
    }
    const std::string table = arguments.value_or("--table", "solves");
    const std::string format = arguments.value_or("--format", "json");
    const auto out = arguments.value("--out");
    const std::string database_path = effective_database_path(settings);
    const auto aliases_database = [&] {
        return out.has_value() && !out->empty() && export_aliases_database(*out, database_path);
    };
    try {
        // Check before creating/opening the source, then again before writing
        // because opening SQLite can make a previously absent sidecar exist.
        if (aliases_database()) {
            result.code = ExitCode::Failure;
            result.message = "export output is the source database or one of its sidecar files";
            return result;
        }
        if (out.has_value() && !out->empty()) {
            (void)inspect_export_destination(*out);
        }
        data::Database database = data::Database::open(database_path);
        std::string payload;
        if (format == "csv") {
            if (table == "solves") {
                payload = data::to_csv(database.solves("", std::nullopt));
            } else if (table == "experiments") {
                payload = data::to_csv(database.experiments(std::nullopt));
            } else {
                result.code = ExitCode::Usage;
                result.message = "--table must be solves or experiments";
                return result;
            }
        } else if (format == "json") {
            json::Value list = json::Value::array();
            if (table == "solves") {
                for (const auto& record : database.solves("", std::nullopt)) {
                    list.push(record.to_json());
                }
            } else if (table == "experiments") {
                for (const auto& record : database.experiments(std::nullopt)) {
                    list.push(record.to_json());
                }
            } else {
                result.code = ExitCode::Usage;
                result.message = "--table must be solves or experiments";
                return result;
            }
            payload = list.dump(2) + "\n";
        } else {
            result.code = ExitCode::Usage;
            result.message = "--format must be json or csv";
            return result;
        }

        if (out.has_value() && !out->empty()) {
            if (aliases_database()) {
                result.code = ExitCode::Failure;
                result.message = "export output is the source database or one of its sidecar files";
                return result;
            }
            publish_export(*out, database_path, payload);
            if (!settings.quiet) {
                print_line("wrote " + std::to_string(payload.size()) + " bytes to " + *out);
            }
        } else {
            std::cout << payload << std::flush;
            if (!std::cout) {
                result.code = ExitCode::Failure;
                result.message = "cannot finish writing export";
                return result;
            }
        }
    } catch (const std::exception& exception) {
        result.code = ExitCode::Failure;
        result.message = exception.what();
    }
    return result;
}

CommandResult run_version(const Arguments& arguments, const Settings& settings) {
    (void)arguments;
    (void)settings;
    CommandResult result;
    json::Value document = json::Value::object();
    document["name"] = "rubiks-abyss";
    document["version"] = data::software_version();
    document["environment"] = data::environment_description();
    document["solvers"] = json::Value::array();
    for (const auto& name : solver_names()) {
        document["solvers"].push(name);
    }
    document["capabilities"] = json::Value::object();
    document["capabilities"]["two_phase_solver"] = true;
    document["capabilities"]["pattern_databases"] = true;
    document["capabilities"]["sqlite_experiment_store"] = true;
    document["capabilities"]["lean_formalisation"] = true;
    document["capabilities"]["graphical_environment"] = true;
    document["capabilities"]["distributed_workers"] = true;

    if (settings.json_output) {
        print_json(document);
        return result;
    }
    print_line("rubiks-abyss " + document.string_at("version"));
    print_line("environment: " + document.string_at("environment"));
    print_line("solvers:     kociemba, ida-star, astar, bidirectional, bfs, iddfs, dfs");
    print_line("build type:  " + std::string(
#ifdef NDEBUG
                                     "Release"
#else
                                     "Debug"
#endif
                                     ));
    return result;
}

CommandResult run_discover(const Arguments& arguments, const Settings& settings) {
    CommandResult result;
    if (const auto unknown = arguments.unknown_flags(kDiscoverFlags); !unknown.empty()) {
        return usage_error(unknown, kDiscoverFlags);
    }
    const std::string seed = arguments.value_or("--seed", "abyss-discovery");
    const auto samples = static_cast<std::size_t>(arguments.integer("--samples").value_or(20));
    discovery::DiscoveryEngine engine(seed);

    json::Value document = json::Value::object();
    document["seed"] = seed;
    document["samples"] = samples;
    document["evidence_scale"] = json::Value::array();
    document["evidence_scale"].push("observation");
    document["evidence_scale"].push("computationally-verified");
    document["evidence_scale"].push("formally-proven");

    json::Value results = json::Value::array();
    const std::string hypothesis = arguments.value_or("--hypothesis", "all");
    if (hypothesis == "all") {
        for (const auto& outcome : engine.evaluate_all(samples)) {
            results.push(outcome.to_json());
        }
    } else {
        results.push(engine.evaluate(hypothesis, samples).to_json());
    }
    document["hypotheses"] = std::move(results);
    if (arguments.has("--candidates")) {
        document["candidates"] = engine.generate_and_test_candidates(samples);
    }

    if (settings.json_output) {
        print_json(document);
    } else {
        print_line("hypothesis                     evidence                   verdict");
        for (const auto& row : document.find("hypotheses")->items()) {
            std::ostringstream line;
            line << std::left << std::setw(31) << row.string_at("id") << std::setw(27) << row.string_at("evidence")
                 << (row.bool_at("falsified") ? "falsified"
                                              : (row.bool_at("supported") ? "supported" : "inconclusive"));
            print_line(line.str());
        }
        if (const auto* candidates = document.find("candidates"); candidates != nullptr) {
            print_line("");
            print_line("candidate invariants:");
            for (const auto& row : candidates->find("candidates")->items()) {
                print_line("  " + row.string_at("name") + " (mod " + std::to_string(row.int_at("modulus")) +
                           "): " + row.string_at("status"));
            }
        }
        print_line("");
        print_line("computational evidence only; see prover/ for the formal layer");
    }

    if (arguments.has("--db")) {
        try {
            data::Database database = data::Database::open(effective_database_path(settings));
            data::Experiment record;
            record.id = data::new_experiment_id();
            record.name = "discovery-run";
            record.kind = "discovery";
            record.algorithm = "discovery-engine";
            record.metric = "HTM";
            record.seed = seed;
            record.software_version = data::software_version();
            record.environment = data::environment_description();
            record.started_at = data::utc_timestamp();
            record.duration_seconds = 0.0;
            record.status = "complete";
            record.config["samples"] = samples;
            record.result = document;
            database.record(record);
            if (!settings.quiet && !settings.json_output) {
                print_line("recorded:  " + database.path() + " (" + record.id + ")");
            }
        } catch (const std::exception& exception) {
            result.code = ExitCode::Failure;
            result.message = exception.what();
        }
    }
    return result;
}

}  // namespace abyss::cli
