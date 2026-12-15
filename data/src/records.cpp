// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors

#include "abyss/data/records.hpp"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <random>
#include <sstream>
#include <thread>

#include "abyss/core/facelet.hpp"
#include "abyss/core/serialization.hpp"

namespace abyss::data {
namespace {

std::string csv_escape(const std::string& value) {
    const bool needs_quotes = value.find_first_of(",\"\n\r") != std::string::npos;
    if (!needs_quotes) {
        return value;
    }
    std::string escaped = "\"";
    for (const char c : value) {
        if (c == '"') {
            escaped += "\"\"";
        } else {
            escaped.push_back(c);
        }
    }
    escaped += '"';
    return escaped;
}

void append_row(std::ostringstream& out, const std::vector<std::string>& fields) {
    for (std::size_t i = 0; i < fields.size(); ++i) {
        if (i != 0) {
            out << ',';
        }
        out << csv_escape(fields[i]);
    }
    out << '\n';
}

}  // namespace

json::Value Experiment::to_json() const {
    json::Value value = json::Value::object();
    value["id"] = id;
    value["name"] = name;
    value["kind"] = kind;
    value["algorithm"] = algorithm;
    value["metric"] = metric;
    value["seed"] = seed;
    value["software_version"] = software_version;
    value["environment"] = environment;
    value["started_at"] = started_at;
    value["duration_seconds"] = duration_seconds;
    value["status"] = status;
    value["config"] = config;
    value["result"] = result;
    return value;
}

Experiment Experiment::from_json(const json::Value& value, std::string* error) {
    if (!value.is_object()) {
        if (error != nullptr) {
            *error = "experiment record must be a JSON object";
        }
        return {};
    }
    Experiment record;
    record.id = value.string_at("id");
    record.name = value.string_at("name");
    record.kind = value.string_at("kind", "solve");
    record.algorithm = value.string_at("algorithm");
    record.metric = value.string_at("metric", "HTM");
    record.seed = value.string_at("seed");
    record.software_version = value.string_at("software_version");
    record.environment = value.string_at("environment");
    record.started_at = value.string_at("started_at");
    record.duration_seconds = value.number_at("duration_seconds");
    record.status = value.string_at("status");
    if (const auto* config = value.find("config"); config != nullptr) {
        record.config = *config;
    }
    if (const auto* result = value.find("result"); result != nullptr) {
        record.result = *result;
    }
    if (record.id.empty() && error != nullptr) {
        *error = "experiment record is missing an id";
    }
    return record;
}

json::Value SolveRecord::to_json() const {
    json::Value value = json::Value::object();
    value["experiment_id"] = experiment_id;
    value["state_hex"] = state_hex;
    value["state_facelets"] = state_facelets;
    value["algorithm"] = algorithm;
    value["metric"] = metric;
    value["solution"] = solution;
    value["solution_length"] = solution_length;
    value["status"] = status;
    value["nodes_expanded"] = static_cast<std::size_t>(nodes_expanded);
    value["nodes_generated"] = static_cast<std::size_t>(nodes_generated);
    value["heuristic_evaluations"] = static_cast<std::size_t>(heuristic_evaluations);
    value["elapsed_seconds"] = elapsed_seconds;
    value["verified"] = verified;
    return value;
}

std::string software_version() {
#ifdef ABYSS_VERSION
    return std::string(ABYSS_VERSION);
#else
    return std::string("0.0.0-dev");
#endif
}

std::string environment_description() {
    std::ostringstream out;
#if defined(_WIN32)
    out << "windows";
#elif defined(__APPLE__)
    out << "macos";
#elif defined(__linux__)
    out << "linux";
#else
    out << "unknown";
#endif
#if defined(_MSC_VER)
    out << "|msvc-" << _MSC_VER;
#elif defined(__clang__)
    out << "|clang-" << __clang_major__ << '.' << __clang_minor__;
#elif defined(__GNUC__)
    out << "|gcc-" << __GNUC__ << '.' << __GNUC_MINOR__;
#endif
    out << "|c++" << (__cplusplus / 100 % 100);
    const auto threads = std::thread::hardware_concurrency();
    out << "|cores-" << (threads == 0 ? 1U : threads);
    return out.str();
}

std::string utc_timestamp() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t seconds = std::chrono::system_clock::to_time_t(now);
    std::tm utc{};
#if defined(_WIN32)
    gmtime_s(&utc, &seconds);
#else
    gmtime_r(&seconds, &utc);
#endif
    // Assembled by hand rather than with snprintf: GCC's format-truncation analysis
    // must assume arbitrary ints, which makes any fixed buffer look unsafe.
    const auto two_digits = [](int value) {
        const int clamped = value < 0 ? 0 : value % 100;
        return std::string{static_cast<char>('0' + clamped / 10), static_cast<char>('0' + clamped % 10)};
    };
    return std::to_string(utc.tm_year + 1900) + "-" + two_digits(utc.tm_mon + 1) + "-" + two_digits(utc.tm_mday) + "T" +
           two_digits(utc.tm_hour) + ":" + two_digits(utc.tm_min) + ":" + two_digits(utc.tm_sec) + "Z";
}

std::string new_experiment_id() {
    static std::atomic<std::uint64_t> counter{0};
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    const auto micros = std::chrono::duration_cast<std::chrono::microseconds>(now).count();
    std::mt19937_64 generator(static_cast<std::uint64_t>(micros) ^ (counter++ * 0x9E3779B97F4A7C15ULL));
    const std::uint32_t suffix = static_cast<std::uint32_t>(generator() & 0xFFFFFF);
    std::ostringstream out;
    out << "exp-" << micros << '-' << std::hex << suffix;
    return out.str();
}

SolveRecord make_solve_record(std::string experiment_id,
                              const core::CubieCube& state,
                              const algorithms::Solution& solution) {
    SolveRecord record;
    record.experiment_id = std::move(experiment_id);
    record.state_hex = core::to_hex(state);
    record.state_facelets = core::to_facelet_string(core::to_facelet(state));
    record.solution = core::MoveSequence(solution.moves).to_string();
    record.solution_length = static_cast<std::int64_t>(solution.moves.size());
    record.status = std::string(algorithms::to_string(solution.status));
    record.nodes_expanded = solution.stats.nodes_expanded;
    record.nodes_generated = solution.stats.nodes_generated;
    record.heuristic_evaluations = solution.stats.heuristic_evaluations;
    record.elapsed_seconds = solution.stats.elapsed_seconds;
    record.verified = solution.solved() && algorithms::verify_solution(state, solution.moves);
    return record;
}

std::string to_csv(const std::vector<SolveRecord>& records) {
    std::ostringstream out;
    append_row(out,
               {"experiment_id",
                "algorithm",
                "metric",
                "status",
                "solution_length",
                "nodes_expanded",
                "nodes_generated",
                "heuristic_evaluations",
                "elapsed_seconds",
                "verified",
                "state_hex",
                "solution"});
    for (const auto& record : records) {
        append_row(out,
                   {record.experiment_id,
                    record.algorithm,
                    record.metric,
                    record.status,
                    std::to_string(record.solution_length),
                    std::to_string(record.nodes_expanded),
                    std::to_string(record.nodes_generated),
                    std::to_string(record.heuristic_evaluations),
                    std::to_string(record.elapsed_seconds),
                    record.verified ? "1" : "0",
                    record.state_hex,
                    record.solution});
    }
    return out.str();
}

std::string to_csv(const std::vector<Experiment>& records) {
    std::ostringstream out;
    append_row(out,
               {"id",
                "name",
                "kind",
                "algorithm",
                "metric",
                "seed",
                "software_version",
                "started_at",
                "duration_seconds",
                "status"});
    for (const auto& record : records) {
        append_row(out,
                   {record.id,
                    record.name,
                    record.kind,
                    record.algorithm,
                    record.metric,
                    record.seed,
                    record.software_version,
                    record.started_at,
                    std::to_string(record.duration_seconds),
                    record.status});
    }
    return out.str();
}

}  // namespace abyss::data
