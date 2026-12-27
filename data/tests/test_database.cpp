// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// The experiment store: schema creation, round-tripping records, aggregates, CSV.

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <limits>
#include <map>
#include <numeric>
#include <optional>
#include <random>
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

SolveRecord sample_solve(const std::string& id, const char* scramble, std::uint64_t nodes) {
    const auto moves = core::parse_move_sequence(scramble);
    REQUIRE(moves.has_value());
    const auto state = core::from_moves(*moves);
    algorithms::Solution solution;
    solution.status = algorithms::SolveStatus::Solved;
    solution.moves = moves->inverse().moves();
    solution.stats.nodes_expanded = nodes;
    solution.stats.nodes_generated = nodes * 2;
    solution.stats.heuristic_evaluations = nodes + 3;
    solution.stats.elapsed_seconds = 0.125;
    auto record = make_solve_record(id, state, solution);
    record.algorithm = "fixture-inverse";
    REQUIRE(record.verified);
    return record;
}

std::vector<std::string> solve_documents(const std::vector<SolveRecord>& records) {
    std::vector<std::string> documents;
    for (const auto& record : records) {
        documents.push_back(record.to_json().dump(0));
    }
    return documents;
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

ABYSS_TEST(database_experiment_upsert_preserves_children_and_aggregates) {
    Database database = Database::open(":memory:");
    auto experiment = sample_experiment("exp-update");
    experiment.status = "partial";
    const auto unrelated = sample_experiment("exp-other");
    database.record(experiment);
    database.record(unrelated);

    database.record(sample_solve(experiment.id, "R", 5));
    database.record(sample_solve(unrelated.id, "F2 U", 8));
    database.record(sample_solve(experiment.id, "R U F", 13));
    const auto children = solve_documents(database.solves());
    const auto own_children = solve_documents(database.solves(experiment.id));
    const auto other_children = solve_documents(database.solves(unrelated.id));
    const auto csv_before = to_csv(database.solves());
    const auto summary_before = database.summary().dump(0);

    // Updating every non-key column must leave the parent and its child rows
    // intact, not perform a delete followed by an insert.
    experiment.name = "updated";
    experiment.kind = "benchmark";
    experiment.algorithm = "another-fixture";
    experiment.metric = "QTM";
    experiment.seed = "99";
    experiment.software_version = "0.1-test";
    experiment.environment = "test-environment";
    experiment.started_at = "2026-12-24T11:00:00Z";
    experiment.duration_seconds = 4.5;
    experiment.status = "complete";
    experiment.config = json::Value::object();
    experiment.config["samples"] = 2;
    experiment.result = json::Value::object();
    experiment.result["verified"] = 2;

    for (int repeat = 0; repeat < 3; ++repeat) {
        database.record(experiment);
        CHECK_EQ(database.count("experiments"), static_cast<std::uint64_t>(2));
        CHECK_EQ(database.count("solves"), static_cast<std::uint64_t>(3));
        CHECK_EQ(solve_documents(database.solves()), children);
        CHECK_EQ(solve_documents(database.solves(experiment.id)), own_children);
        CHECK_EQ(solve_documents(database.solves(unrelated.id)), other_children);
        CHECK_EQ(to_csv(database.solves()), csv_before);
        CHECK_EQ(database.summary().dump(0), summary_before);
        const auto records = database.experiments();
        REQUIRE(records.size() == 2);
        for (const auto& row : records) {
            CHECK_EQ(row.to_json().dump(0),
                     row.id == experiment.id ? experiment.to_json().dump(0) : unrelated.to_json().dump(0));
        }
    }
}

ABYSS_TEST(database_experiment_upsert_preserves_children_after_reopening) {
    const auto path = scratch_database("abyss-test-upsert.db");
    auto experiment = sample_experiment("exp-resume");
    experiment.status = "partial";
    const auto first = sample_solve(experiment.id, "R U", 12);
    const auto next = sample_solve(experiment.id, "L2 D", 24);
    {
        Database database = Database::open(path);
        database.record(experiment);
        database.record(first);
    }
    {
        Database database = Database::open(path);
        experiment.status = "complete";
        database.record(experiment);
        database.record(next);
        database.record(experiment);
    }
    {
        Database database = Database::open(path);
        CHECK_EQ(database.schema_version(), kSchemaVersion);
        CHECK_EQ(database.count("experiments"), static_cast<std::uint64_t>(1));
        CHECK_EQ(solve_documents(database.solves(experiment.id)),
                 solve_documents(std::vector<SolveRecord>{first, next}));
        const auto experiments = database.experiments();
        REQUIRE(experiments.size() == 1);
        CHECK_EQ(experiments[0].to_json().dump(0), experiment.to_json().dump(0));
        // Foreign keys still apply; preserving rows is not accomplished by
        // weakening the integrity constraint.
        bool threw = false;
        try {
            database.record(sample_solve("missing-parent", "U", 1));
        } catch (const DatabaseError&) {
            threw = true;
        }
        CHECK(threw);
        CHECK_EQ(database.count("solves"), static_cast<std::uint64_t>(2));
    }
    remove_database(path);
}

ABYSS_TEST(database_reads_complete_text_after_reopening) {
    const auto path = scratch_database("abyss-test-text.db");
    const std::string prefix = "experiment";
    auto first = sample_experiment(prefix + std::string("\0one", 4));
    auto second = sample_experiment(prefix + std::string("\0two", 4));
    first.started_at = second.started_at = "2026-12-25T00:00:00Z";
    first.name = std::string("\0label\0", 7);
    first.environment = std::string("linux\0compiler", 14);
    first.seed = std::string("42\0", 3);
    second.name.clear();
    second.environment = "UTF-8: \xc3\xb1\xe2\x82\xac\xf0\x9f\x8c\x8d";
    auto a = sample_solve(first.id, "R U", 5);
    auto b = sample_solve(second.id, "F2 U", 8);
    a.algorithm = std::string("fixture\0one", 11);
    b.algorithm = std::string("fixture\0two", 11);
    a.metric = std::string("HTM\0", 4);
    b.status = std::string("\0status", 7);
    {
        Database database = Database::open(path);
        database.record(first);
        database.record(second);
        database.record(a);
        database.record(b);
    }
    {
        Database database = Database::open(path);
        const auto experiments = database.experiments();
        REQUIRE(experiments.size() == 2);
        CHECK_EQ(experiments[0].to_json().dump(0), second.to_json().dump(0));
        CHECK_EQ(experiments[1].to_json().dump(0), first.to_json().dump(0));
        CHECK_EQ(solve_documents(database.solves()), solve_documents(std::vector<SolveRecord>{a, b}));
        CHECK_EQ(solve_documents(database.solves(first.id)), solve_documents(std::vector<SolveRecord>{a}));
        CHECK_EQ(solve_documents(database.solves(second.id)), solve_documents(std::vector<SolveRecord>{b}));
        CHECK_EQ(to_csv(database.solves()), to_csv(std::vector<SolveRecord>{a, b}));
        const auto summary = database.summary();
        const auto* rows = summary.find("algorithms");
        REQUIRE(rows != nullptr);
        REQUIRE(rows->size() == 2);
        CHECK_EQ(rows->items()[0].string_at("algorithm"), a.algorithm);
        CHECK_EQ(rows->items()[1].string_at("algorithm"), b.algorithm);
        CHECK_EQ(rows->items()[0].int_at("runs"), 1);
        CHECK_EQ(rows->items()[1].int_at("runs"), 1);
    }
    remove_database(path);
}

ABYSS_TEST(database_summary_medians_use_every_record_and_independent_orderings) {
    const auto path = scratch_database("abyss-test-medians.db");
    const auto experiment = sample_experiment("median-fixture");
    using Observation = std::pair<std::int64_t, double>;
    std::map<std::string, std::vector<Observation>> groups{
        {"", {{3, 0.125}}},
        {"even", {{31, 0.25}, {1, 16.0}, {8, 2.0}, {3, 4.0}}},
        {"odd", {{30, 0.25}, {2, 8.0}, {5, 2.0}, {7, 4.0}, {5, 1.0}}},
        {std::string("same\0a", 6), {{0, 0.0}, {1, 0.125}}},
        {std::string("same\0b", 6), {{12, 0.5}, {12, 0.5}, {12, 0.5}}},
        {"large", {}},
    };
    // More rows than the public solves() retrieval limit, with different
    // orderings for length and timing and many repeated rank values.
    for (std::size_t i = 0; i < 1026; ++i) {
        groups["large"].emplace_back(static_cast<std::int64_t>((i * 17) % 37),
                                     static_cast<double>((i * 67) % 101) / 8.0);
    }
    const auto seed = sample_solve(experiment.id, "R U", 5);
    std::vector<SolveRecord> rows;
    std::map<std::string, std::size_t> verified;
    for (const auto& [algorithm, observations] : groups) {
        for (std::size_t i = 0; i < observations.size(); ++i) {
            // Deliberately constructed aggregate records; these lengths
            // and timings are not measurements of the fixture solution.
            auto record = seed;
            record.algorithm = algorithm;
            record.solution_length = observations[i].first;
            record.elapsed_seconds = observations[i].second;
            record.verified = i % 3 != 0;
            record.status = record.verified ? "solved" : "unverified";
            verified[algorithm] += static_cast<std::size_t>(record.verified);
            rows.push_back(std::move(record));
        }
    }
    std::mt19937 rng(62401);
    std::shuffle(rows.begin(), rows.end(), rng);
    {
        Database database = Database::open(path);
        const auto empty = database.summary();
        REQUIRE(empty.find("algorithms") != nullptr);
        CHECK_EQ(empty.find("algorithms")->size(), static_cast<std::size_t>(0));
        database.record(experiment);
        for (const auto& record : rows) {
            database.record(record);
        }
    }
    {
        Database database = Database::open(path);
        const auto summary = database.summary();
        CHECK_EQ(summary.int_at("solves"), static_cast<std::int64_t>(rows.size()));
        const auto* algorithms = summary.find("algorithms");
        REQUIRE(algorithms != nullptr);
        REQUIRE(algorithms->size() == groups.size());
        std::size_t position = 0;
        for (const auto& [name, observations] : groups) {
            const auto& row = algorithms->items()[position++];
            CHECK_EQ(row.string_at("algorithm"), name);
            CHECK_EQ(row.int_at("runs"), static_cast<std::int64_t>(observations.size()));
            CHECK_EQ(row.int_at("verified"), static_cast<std::int64_t>(verified.at(name)));
            std::vector<double> lengths, seconds;
            for (const auto& [length, elapsed] : observations) {
                lengths.push_back(static_cast<double>(length));
                seconds.push_back(elapsed);
            }
            std::sort(lengths.begin(), lengths.end());
            std::sort(seconds.begin(), seconds.end());
            const auto middle = [](const std::vector<double>& sorted) {
                const auto n = sorted.size();
                return (sorted[(n - 1) / 2] + sorted[n / 2]) / 2.0;
            };
            REQUIRE(row.find("median_length") != nullptr);
            REQUIRE(row.find("median_seconds") != nullptr);
            CHECK_NEAR(row.number_at("median_length"), middle(lengths), 1e-12);
            CHECK_NEAR(row.number_at("median_seconds"), middle(seconds), 1e-12);
            CHECK_NEAR(row.number_at("mean_length"),
                       std::accumulate(lengths.begin(), lengths.end(), 0.0) / static_cast<double>(lengths.size()),
                       1e-12);
            CHECK_NEAR(row.number_at("mean_seconds"),
                       std::accumulate(seconds.begin(), seconds.end(), 0.0) / static_cast<double>(seconds.size()),
                       1e-12);
            CHECK_EQ(row.int_at("min_length"), static_cast<std::int64_t>(lengths.front()));
            CHECK_EQ(row.int_at("max_length"), static_cast<std::int64_t>(lengths.back()));
        }
    }
    remove_database(path);
}

ABYSS_TEST(database_explicit_unbounded_retrieval_preserves_default_and_filtered_limits) {
    auto database = Database::open(":memory:");
    auto experiment = sample_experiment("exp-first");
    experiment.started_at = "2026-01-01T00:00:00Z";
    database.record(experiment);
    auto other = experiment;
    other.id = "exp-other";
    database.record(other);
    for (int i = 0; i < 129; ++i) {
        experiment.id = "extra-" + std::to_string(i);
        database.record(experiment);
    }
    SolveRecord solve;
    solve.experiment_id = "exp-first";
    for (int i = 0; i < 1031; ++i) {
        solve.solution_length = i;
        database.record(solve);
    }
    solve.experiment_id = "exp-other";
    database.record(solve);

    CHECK_EQ(database.experiments().size(), std::size_t{100});
    CHECK_EQ(database.solves().size(), std::size_t{1000});
    CHECK(database.experiments(0).empty());
    CHECK(database.solves("", 0).empty());
    CHECK_EQ(database.experiments(1).size(), std::size_t{1});
    CHECK_EQ(database.solves("", 1).size(), std::size_t{1});
    CHECK_EQ(database.experiments(std::nullopt).size(), std::size_t{131});
    const auto all = database.solves("", std::nullopt);
    REQUIRE(all.size() == 1032);
    for (std::size_t i = 0; i < 1031; ++i) {
        CHECK_EQ(all[i].solution_length, static_cast<std::int64_t>(i));
        CHECK_EQ(all[i].experiment_id, std::string("exp-first"));
    }
    CHECK_EQ(all.back().experiment_id, std::string("exp-other"));
    const auto filtered = database.solves("exp-first", std::nullopt);
    REQUIRE(filtered.size() == 1031);
    CHECK_EQ(filtered.front().solution_length, 0);
    CHECK_EQ(filtered.back().solution_length, 1030);
    CHECK_EQ(database.solves("exp-first", 7).size(), std::size_t{7});
    CHECK(database.solves("missing", std::nullopt).empty());
    CHECK_EQ(database.experiments(std::numeric_limits<std::size_t>::max()).size(), std::size_t{131});
    CHECK_EQ(database.solves("", std::numeric_limits<std::size_t>::max()).size(), std::size_t{1032});
}
