// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// The experiment store: schema creation, round-tripping records, aggregates, CSV.

#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include "abyss/algorithms/kociemba/solver.hpp"
#include "abyss/core/facelet.hpp"
#include "abyss/core/rng.hpp"
#include "abyss/core/scramble.hpp"
#include "abyss/core/serialization.hpp"
#include "abyss/data/database.hpp"
#include "abyss_test.hpp"

using namespace abyss;
using namespace abyss::data;

namespace {

void remove_database(const std::string& path) {
    std::error_code error;
    std::filesystem::remove(path, error);
    std::filesystem::remove(path + "-wal", error);
    std::filesystem::remove(path + "-shm", error);
}

std::string scratch_database(const char* name) {
    const auto path = (std::filesystem::temp_directory_path() / name).string();
    std::error_code error;
    std::filesystem::remove(path, error);
    std::filesystem::remove(path + "-wal", error);
    std::filesystem::remove(path + "-shm", error);
    return path;
}

Experiment sample_experiment(const std::string& id) {
    Experiment experiment;
    experiment.id = id;
    experiment.name = "unit-test";
    experiment.kind = "solve";
    experiment.algorithm = "kociemba-two-phase";
    experiment.metric = "HTM";
    experiment.seed = "42";
    experiment.software_version = software_version();
    experiment.environment = environment_description();
    experiment.started_at = utc_timestamp();
    experiment.duration_seconds = 0.25;
    experiment.status = "solved";
    experiment.config["max_depth"] = 24;
    experiment.result["mean_length"] = 20.5;
    return experiment;
}

}  // namespace

ABYSS_TEST(database_creates_schema_and_reports_version) {
    const std::string path = scratch_database("abyss-test-schema.db");
    Database database = Database::open(path);
    CHECK_EQ(database.schema_version(), kSchemaVersion);
    CHECK_EQ(database.count("experiments"), static_cast<std::uint64_t>(0));
    CHECK_EQ(database.count("solves"), static_cast<std::uint64_t>(0));
    remove_database(path);
}

ABYSS_TEST(database_round_trips_experiments) {
    const std::string path = scratch_database("abyss-test-experiments.db");
    {
        Database database = Database::open(path);
        const Experiment experiment = sample_experiment("exp-1");
        database.record(experiment);
        const auto records = database.experiments();
        REQUIRE(records.size() == 1);
        CHECK_EQ(records[0].id, std::string("exp-1"));
        CHECK_EQ(records[0].algorithm, std::string("kociemba-two-phase"));
        CHECK_EQ(records[0].config.int_at("max_depth"), 24);
        CHECK_NEAR(records[0].result.number_at("mean_length"), 20.5, 1e-9);
        CHECK_EQ(database.count("experiments"), static_cast<std::uint64_t>(1));
    }
    remove_database(path);
}

ABYSS_TEST(database_records_solves_and_aggregates) {
    const std::string path = scratch_database("abyss-test-solves.db");
    {
        Database database = Database::open(path);
        database.record(sample_experiment("exp-2"));

        algorithms::KociembaSolver solver;
        core::Random rng(2024);
        for (int trial = 0; trial < 3; ++trial) {
            const core::CubieCube state = core::random_state(rng);
            const algorithms::Solution solution = solver.solve(state, algorithms::SolveOptions{.max_depth = 24});
            SolveRecord record = make_solve_record("exp-2", state, solution);
            record.algorithm = "kociemba-two-phase";
            CHECK(record.verified);
            database.record(record);
        }
        const auto solves = database.solves("exp-2");
        CHECK_EQ(solves.size(), static_cast<std::size_t>(3));
        for (const auto& solve : solves) {
            CHECK(solve.verified);
            CHECK(solve.solution_length >= 1);
            CHECK(solve.state_hex.rfind("cx1:", 0) == 0);
            CHECK_EQ(solve.state_facelets.size(), static_cast<std::size_t>(54));
        }

        const json::Value summary = database.summary();
        CHECK_EQ(summary.int_at("experiments"), 1);
        CHECK_EQ(summary.int_at("solves"), 3);
        const auto* rows = summary.find("algorithms");
        REQUIRE(rows != nullptr);
        REQUIRE(rows->size() == 1);
        CHECK_EQ(rows->items()[0].string_at("algorithm"), std::string("kociemba-two-phase"));
        CHECK_EQ(rows->items()[0].int_at("runs"), 3);
        CHECK(rows->items()[0].number_at("mean_length") >= 1.0);
    }
    remove_database(path);
}

ABYSS_TEST(database_stores_states_and_exports_csv) {
    const std::string path = scratch_database("abyss-test-states.db");
    {
        Database database = Database::open(path);
        database.record(sample_experiment("exp-3"));
        const core::CubieCube state = core::from_moves(*core::parse_move_sequence("R U F"));
        database.remember_state(core::to_hex(state), core::to_facelet_string(core::to_facelet(state)), "unit-test");
        database.remember_state(core::to_hex(state), core::to_facelet_string(core::to_facelet(state)), "unit-test");
        CHECK_EQ(database.count("states"), static_cast<std::uint64_t>(1));  // duplicate ignored

        const auto experiments_csv = to_csv(database.experiments());
        CHECK(experiments_csv.find("experiment_id") == std::string::npos);
        CHECK(experiments_csv.find("kociemba-two-phase") != std::string::npos);

        const auto solves_csv = to_csv(database.solves());
        CHECK(solves_csv.find("solution_length") != std::string::npos);
    }
    remove_database(path);
}

ABYSS_TEST(database_rejects_unknown_tables) {
    const std::string path = scratch_database("abyss-test-reject.db");
    Database database = Database::open(path);
    bool threw = false;
    try {
        (void)database.count("secrets");
    } catch (const DatabaseError&) {
        threw = true;
    }
    CHECK(threw);
    remove_database(path);
}

ABYSS_TEST(records_serialise_round_trip) {
    const Experiment experiment = sample_experiment("exp-4");
    const json::Value document = experiment.to_json();
    std::string error;
    const Experiment restored = Experiment::from_json(document, &error);
    CHECK(error.empty());
    CHECK_EQ(restored.id, experiment.id);
    CHECK_EQ(restored.seed, experiment.seed);
    CHECK_EQ(restored.config.dump(0), experiment.config.dump(0));
}

ABYSS_TEST(environment_description_is_non_empty) {
    CHECK(!environment_description().empty());
    CHECK(!software_version().empty());
    CHECK_EQ(utc_timestamp().size(), static_cast<std::size_t>(20));
    CHECK_EQ(utc_timestamp().back(), 'Z');
    CHECK(new_experiment_id().rfind("exp-", 0) == 0);
}
