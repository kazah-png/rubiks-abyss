// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// Experiment records: the reproducible unit of research in this platform.
//
// A record is only useful if a later reader can rerun it, so every record carries
// the algorithm, its configuration, the random seed, the software version, the
// execution environment, the inputs and the outputs. The JSON forms are the
// interchange format; the SQLite store keeps the same fields as columns so that
// queries and aggregates stay possible.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "abyss/algorithms/search.hpp"
#include "abyss/core/cubie.hpp"
#include "abyss/json.hpp"

namespace abyss::data {

inline constexpr int kSchemaVersion = 1;

//! A complete, rerunnable experiment record.
struct Experiment {
    std::string id;
    std::string name;
    std::string kind{"solve"};  //!< solve | benchmark | discovery | validation
    std::string algorithm;
    std::string metric{"HTM"};
    std::string seed;
    std::string software_version;
    std::string environment;
    std::string started_at;  //!< ISO-8601 UTC
    double duration_seconds = 0.0;
    std::string status;
    json::Value config = json::Value::object();
    json::Value result = json::Value::object();

    json::Value to_json() const;
    static Experiment from_json(const json::Value& value, std::string* error = nullptr);
};

//! One solver run recorded against an experiment.
struct SolveRecord {
    std::string experiment_id;
    std::string state_hex;
    std::string state_facelets;
    std::string algorithm;
    std::string metric{"HTM"};
    std::string solution;
    std::int64_t solution_length = 0;
    std::string status;
    std::uint64_t nodes_expanded = 0;
    std::uint64_t nodes_generated = 0;
    std::uint64_t heuristic_evaluations = 0;
    double elapsed_seconds = 0.0;
    bool verified = false;

    json::Value to_json() const;
};

//! Software version string baked into every record.
std::string software_version();
//! Best-effort description of the execution environment (OS, compiler, CPU count).
std::string environment_description();
//! ISO-8601 UTC timestamp for "now".
std::string utc_timestamp();

//! Stable, human-readable identifier for a new experiment (time + counter + random suffix).
std::string new_experiment_id();

//! Builds a solve record from a solver result.
SolveRecord make_solve_record(std::string experiment_id,
                              const core::CubieCube& state,
                              const algorithms::Solution& solution);

//! CSV rendering of solve records, with a stable column order.
std::string to_csv(const std::vector<SolveRecord>& records);
//! CSV rendering of experiment records (header only when empty).
std::string to_csv(const std::vector<Experiment>& records);

}  // namespace abyss::data
