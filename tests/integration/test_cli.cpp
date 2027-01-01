// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// End-to-end tests of the `abyss` executable: exit codes, JSON contracts and
// the solve/validate/replay workflow. These run the real binary through the
// shell, so they catch argument parsing and process-level regressions that unit
// tests cannot see.

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "abyss/core/facelet.hpp"
#include "abyss/core/scramble.hpp"
#include "abyss/core/serialization.hpp"
#include "abyss/core/validation.hpp"
#include "abyss/data/database.hpp"
#include "abyss/json.hpp"
#include "abyss_test.hpp"
#include "sqlite3.h"

#if !defined(_WIN32)
#include <sys/wait.h>
#endif

namespace {

#ifndef ABYSS_CLI_PATH
#error "ABYSS_CLI_PATH must be defined by the build system"
#endif

struct CliRun {
    int exit_code = -1;
    std::string output;
    std::string command;
};

std::string quote(const std::string& text) {
    return "\"" + text + "\"";
}

//! POSIX `std::system` returns a wait status, Windows returns the exit code.
int decode_status(int raw) {
#if defined(_WIN32)
    return raw;
#else
    if (raw == -1) {
        return -1;
    }
    return WIFEXITED(raw) ? WEXITSTATUS(raw) : -1;
#endif
}

CliRun run_cli(const std::string& arguments, const std::string& shell_setup = "") {
    static int counter = 0;
    const auto out_path = std::filesystem::temp_directory_path() /
                          ("abyss-cli-" + std::to_string(reinterpret_cast<std::uintptr_t>(&counter)) + "-" +
                           std::to_string(counter++) + ".txt");
#if defined(_WIN32)
    // `call` keeps the command from starting with a quote: the C runtime would
    // otherwise re-quote the whole line for cmd.exe and break the redirection.
    const std::string prefix = "call ";
#else
    const std::string prefix;
#endif
    const std::string command = shell_setup + prefix + quote(ABYSS_CLI_PATH) + " " + arguments + " > " +
                                quote(out_path.string()) + (shell_setup.empty() ? "" : " 2>&1");
    const int code = decode_status(std::system(command.c_str()));
    CliRun run;
    run.exit_code = code;
    run.command = command;
    std::ifstream stream(out_path);
    std::ostringstream buffer;
    buffer << stream.rdbuf();
    run.output = buffer.str();
    std::error_code error;
    std::filesystem::remove(out_path, error);
    return run;
}

abyss::json::Value parse_json(const std::string& text) {
    std::string error;
    const auto value = abyss::json::Value::parse(text, &error);
    if (!value.has_value()) {
        throw abyss::test::Failure("CLI did not emit valid JSON: " + error + "\n" + text);
    }
    return *value;
}

std::string temp_database(const std::string& name) {
    // Unique per call: a previous run (or a crashed process) can leave the file
    // locked on Windows, and a shared name would make the suite flaky.
    static int counter = 0;
    const auto path = std::filesystem::temp_directory_path() / (std::to_string(counter++) + "-" + name);
    std::error_code error;
    std::filesystem::remove(path, error);
    std::filesystem::remove(path.string() + "-wal", error);
    std::filesystem::remove(path.string() + "-shm", error);
    return path.string();
}

}  // namespace

ABYSS_TEST(cli_version_reports_machine_readable_build) {
    const CliRun run = run_cli("version --json");
    CHECK_EQ(run.exit_code, 0);
    const abyss::json::Value document = parse_json(run.output);
    CHECK_EQ(document.string_at("name"), std::string("rubiks-abyss"));
    CHECK(!document.string_at("version").empty());
    CHECK(document.find("solvers")->size() >= 7);
}

ABYSS_TEST(cli_scramble_emits_parseable_moves) {
    const CliRun run = run_cli("scramble --length 15 --seed cli-test --json");
    CHECK_EQ(run.exit_code, 0);
    const abyss::json::Value document = parse_json(run.output);
    const auto* scrambles = document.find("scrambles");
    REQUIRE(scrambles != nullptr);
    REQUIRE(scrambles->size() == 1);
    const std::string moves = scrambles->items()[0].string_at("moves");
    std::string error;
    const auto sequence = abyss::core::parse_move_sequence(moves, &error);
    REQUIRE(sequence.has_value());
    CHECK_EQ(sequence->size(), static_cast<std::size_t>(15));
    CHECK(abyss::core::has_no_consecutive_face_repeat(*sequence));
    const auto state = abyss::core::from_hex(scrambles->items()[0].find("state")->string_at("hex"));
    REQUIRE(state.has_value());
    CHECK(abyss::core::is_reachable(*state));
}

ABYSS_TEST(cli_solve_returns_a_verified_solution) {
    const CliRun run = run_cli("solve --scramble \"R U F2 D' L\" --algorithm kociemba --json");
    CHECK_EQ(run.exit_code, 0);
    const abyss::json::Value document = parse_json(run.output);
    CHECK_EQ(document.string_at("status"), std::string("solved"));
    CHECK(document.bool_at("verified"));
    const std::string solution = document.string_at("solution");
    const auto moves = abyss::core::parse_move_sequence(solution);
    REQUIRE(moves.has_value());
    const auto state = abyss::core::from_hex(document.find("state")->string_at("hex"));
    REQUIRE(state.has_value());
    CHECK(abyss::core::CubieCube::solved().applied(*moves).is_solved() == false);
    CHECK(state->applied(*moves).is_solved());
}

ABYSS_TEST(cli_validate_distinguishes_legal_and_illegal_states) {
    const CliRun solved = run_cli("validate --state solved --json");
    CHECK_EQ(solved.exit_code, 0);
    CHECK_EQ(parse_json(solved.output).string_at("status"), std::string("solved"));

    // A single flipped edge is a legal-looking but unreachable position.
    const auto solved_cube = abyss::core::CubieCube::solved();
    abyss::core::CubieCube flipped = solved_cube;
    flipped.co[0] = 1;
    const CliRun invalid = run_cli("validate --state " + abyss::core::to_hex(flipped) + " --json");
    CHECK_EQ(invalid.exit_code, 3);
    CHECK_EQ(parse_json(invalid.output).string_at("status"), std::string("unreachable"));
}

ABYSS_TEST(cli_validate_rejects_fractional_json_state) {
    const auto state = abyss::core::CubieCube::solved();
    const auto path = std::filesystem::temp_directory_path() /
                      ("abyss-fractional-state-" + std::to_string(reinterpret_cast<std::uintptr_t>(&state)) + ".json");
    auto document = abyss::core::to_json(state);
    {
        std::ofstream file(path);
        file << document.dump();
    }
    const auto valid = run_cli("validate --state " + quote("@" + path.string()) + " --json");
    document["eo"].items()[0] = 0.5;
    {
        std::ofstream file(path);
        file << document.dump();
    }
    const auto invalid = run_cli("validate --state " + quote("@" + path.string()) + " --json");
    std::error_code error;
    std::filesystem::remove(path, error);
    CHECK_EQ(valid.exit_code, 0);
    CHECK_EQ(invalid.exit_code, 2);
}

ABYSS_TEST(cli_replay_verifies_each_step) {
    const CliRun good = run_cli("replay --scramble \"R U\" --moves \"U' R'\" --json");
    CHECK_EQ(good.exit_code, 0);
    CHECK(parse_json(good.output).bool_at("solved"));

    const CliRun bad = run_cli("replay --scramble \"R U\" --moves \"R\" --json");
    CHECK_EQ(bad.exit_code, 1);
    CHECK(!parse_json(bad.output).bool_at("solved"));
}

ABYSS_TEST(cli_inspect_reports_the_net_and_facelets) {
    const CliRun run = run_cli("inspect --state solved --json");
    CHECK_EQ(run.exit_code, 0);
    const abyss::json::Value document = parse_json(run.output);
    CHECK_EQ(document.string_at("facelets"), std::string("UUUUUUUUURRRRRRRRRFFFFFFFFFDDDDDDDDDLLLLLLLLLBBBBBBBBB"));
    CHECK(document.string_at("net").find("LLL FFF RRR BBB") != std::string::npos);
}

ABYSS_TEST(cli_benchmark_records_reproducible_runs) {
    const std::string database = temp_database("abyss-cli-bench.db");
    const std::string csv = (std::filesystem::temp_directory_path() / "abyss-cli-bench.csv").string();
    std::error_code error;
    std::filesystem::remove(csv, error);

    const CliRun run = run_cli("benchmark --algorithm kociemba --states 3 --seed cli-bench --json --db " +
                               quote(database) + " --csv " + quote(csv));
    CHECK_EQ(run.exit_code, 0);
    const abyss::json::Value report = parse_json(run.output);
    CHECK_EQ(report.int_at("states"), 3);
    CHECK_EQ(report.string_at("seed"), std::string("cli-bench"));
    const auto* results = report.find("results");
    REQUIRE(results != nullptr);
    REQUIRE(results->size() == 1);
    CHECK_EQ(results->items()[0].int_at("verified"), 3);
    CHECK(results->items()[0].number_at("mean_length") >= 15.0);

    CHECK(std::filesystem::exists(csv));
    std::ifstream csv_stream(csv);
    std::ostringstream csv_text;
    csv_text << csv_stream.rdbuf();
    CHECK(csv_text.str().find("solution_length") != std::string::npos);

    // The same seed must produce the same aggregate, and the database must hold the runs.
    const CliRun repeat = run_cli("benchmark --algorithm kociemba --states 3 --seed cli-bench --json");
    CHECK_EQ(repeat.exit_code, 0);
    const abyss::json::Value repeated = parse_json(repeat.output);
    CHECK_NEAR(repeated.find("results")->items()[0].number_at("mean_length"),
               results->items()[0].number_at("mean_length"),
               1e-9);

    const CliRun analyze = run_cli("analyze --db " + quote(database) + " --json");
    CHECK_EQ(analyze.exit_code, 0);
    const abyss::json::Value summary = parse_json(analyze.output);
    CHECK_EQ(summary.int_at("experiments"), 1);
    CHECK_EQ(summary.int_at("solves"), 3);
    const auto* algorithms = summary.find("algorithms");
    REQUIRE(algorithms != nullptr);
    REQUIRE(algorithms->size() == 1);
    const auto& aggregate = algorithms->items()[0];
    REQUIRE(aggregate.find("median_length") != nullptr);
    REQUIRE(aggregate.find("median_seconds") != nullptr);
    CHECK_NEAR(aggregate.number_at("median_length"), results->items()[0].number_at("median_length"), 1e-9);
    CHECK(aggregate.number_at("median_seconds") >= 0.0);
    const CliRun table = run_cli("analyze --db " + quote(database));
    CHECK_EQ(table.exit_code, 0);
    CHECK(table.output.find("median len") != std::string::npos);
    CHECK(table.output.find("median s") != std::string::npos);

    const CliRun export_csv = run_cli("export --db " + quote(database) + " --table solves --format csv");
    CHECK_EQ(export_csv.exit_code, 0);
    CHECK(export_csv.output.find("kociemba") != std::string::npos);

    std::filesystem::remove(database, error);
    std::filesystem::remove(csv, error);
}

ABYSS_TEST(cli_rejects_unknown_options_and_states) {
    const CliRun unknown = run_cli("solve --scramble \"R\" --bogus");
    CHECK_EQ(unknown.exit_code, 2);

    const CliRun malformed = run_cli("validate --state not-a-cube");
    CHECK_EQ(malformed.exit_code, 2);

    const CliRun nonsense = run_cli("frobnicate");
    CHECK_EQ(nonsense.exit_code, 2);
}

ABYSS_TEST(cli_discovery_run_produces_classified_evidence) {
    const CliRun run = run_cli("discover --samples 3 --json --hypothesis orientation-invariant");
    CHECK_EQ(run.exit_code, 0);
    const abyss::json::Value document = parse_json(run.output);
    const auto* hypotheses = document.find("hypotheses");
    REQUIRE(hypotheses != nullptr);
    REQUIRE(hypotheses->size() == 1);
    const abyss::json::Value& result = hypotheses->items()[0];
    CHECK_EQ(result.string_at("id"), std::string("orientation-invariant"));
    CHECK_EQ(result.string_at("evidence"), std::string("computationally-verified"));
    CHECK(result.bool_at("supported"));
    CHECK(!result.bool_at("falsified"));
}

ABYSS_TEST(cli_discovery_reports_exact_quarter_turn_orders) {
    const CliRun run = run_cli("discover --samples 1 --json --hypothesis quarter-turn-order");
    CHECK_EQ(run.exit_code, 0);
    const abyss::json::Value document = parse_json(run.output);
    const auto* hypotheses = document.find("hypotheses");
    REQUIRE(hypotheses != nullptr);
    REQUIRE(hypotheses->size() == 1);
    const auto& result = hypotheses->items()[0];
    CHECK_EQ(result.string_at("evidence"), std::string("computationally-verified"));
    CHECK(result.bool_at("supported"));
    CHECK(!result.bool_at("falsified"));
    CHECK_EQ(result.int_at("samples"), 6);
    const auto* data = result.find("data");
    REQUIRE(data != nullptr);
    const auto* orders = data->find("orders");
    REQUIRE(orders != nullptr);
    CHECK_EQ(orders->size(), static_cast<std::size_t>(6));
    for (const char* face : {"U", "R", "F", "D", "L", "B"}) {
        CHECK_EQ(orders->int_at(face), 4);
    }
}

ABYSS_TEST(cli_experiment_file_runs_and_records) {
    const auto config_path = std::filesystem::temp_directory_path() / "abyss-cli-experiment.json";
    {
        std::ofstream config(config_path);
        config
            << R"({"name":"cli-experiment","algorithm":"kociemba","states":2,"seed":"cli-exp","distribution":"uniform","max_depth":24})";
    }
    const std::string database = temp_database("abyss-cli-exp.db");
    const CliRun run =
        run_cli("experiment run --config " + quote(config_path.string()) + " --db " + quote(database) + " --json");
    CHECK_EQ(run.exit_code, 0);
    const abyss::json::Value report = parse_json(run.output);
    CHECK_EQ(report.int_at("states"), 2);

    const CliRun list = run_cli("experiment list --db " + quote(database) + " --json");
    CHECK_EQ(list.exit_code, 0);
    CHECK(parse_json(list.output).size() == 1);

    std::error_code error;
    std::filesystem::remove(config_path, error);
    std::filesystem::remove(database, error);
}

ABYSS_TEST(cli_facelet_validation_rejects_structural_layout_errors) {
    auto facelets = abyss::core::FaceletCube::solved();
    const auto good = run_cli("validate --state " + abyss::core::to_facelet_string(facelets) + " --json");
    CHECK_EQ(good.exit_code, 0);
    std::swap(facelets.stickers[4], facelets.stickers[13]);
    const auto invalid = run_cli("validate --state " + abyss::core::to_facelet_string(facelets) + " --json");
    CHECK_EQ(invalid.exit_code, 2);
    auto corners = abyss::core::CubieCube::solved();
    corners.cp[0] = 1;
    corners.cp[5] = 4;
    auto edges = abyss::core::CubieCube::solved();
    edges.ep[0] = 2;
    edges.ep[6] = 4;
    for (const auto& state : {corners, edges}) {
        const auto text = abyss::core::to_facelet_string(abyss::core::to_facelet(state));
        CHECK_EQ(run_cli("validate --state " + text + " --json").exit_code, 2);
    }
}

ABYSS_TEST(cli_exports_every_row_beyond_the_old_fixed_limit) {
    // Build an inert store through the production schema, then insert in
    // bulk using the vendored SQLite rather than 200,002 fsync transactions.
    const std::string database = (std::filesystem::temp_directory_path() / "abyss-cli-complete-export.db").string();
    const std::string output = database + ".export";
    std::error_code error;
    for (const auto& path : {database, database + "-wal", database + "-shm", output}) {
        std::filesystem::remove(path, error);
    }
    {
        const auto created = abyss::data::Database::open(database);
        REQUIRE(created.schema_version() == abyss::data::kSchemaVersion);
    }
    sqlite3* handle = nullptr;
    const int opened = sqlite3_open_v2(database.c_str(), &handle, SQLITE_OPEN_READWRITE, nullptr);
    if (opened != SQLITE_OK) {
        sqlite3_close(handle);
        ABYSS_FAIL("cannot open test fixture");
    }
    const int inserted = sqlite3_exec(
        handle,
        "WITH RECURSIVE seq(i) AS (SELECT 0 UNION ALL SELECT i+1 FROM seq WHERE i<100000) "
        "INSERT INTO experiments SELECT printf('exp-%06d',i),'fixture','solve','synthetic','HTM','seed',"
        "'1','local','2026-01-01T00:00:00Z',0.0,'solved','{}','{}' FROM seq; "
        "WITH RECURSIVE seq(i) AS (SELECT 0 UNION ALL SELECT i+1 FROM seq WHERE i<100000) "
        "INSERT INTO solves (experiment_id,state_hex,state_facelets,algorithm,metric,solution,solution_length,"
        "status,nodes_expanded,nodes_generated,heuristic_evaluations,elapsed_seconds,verified) "
        "SELECT printf('exp-%06d',i),'state','faces','synthetic','HTM','',i,'solved',i,i,i,0.0,1 FROM seq;",
        nullptr,
        nullptr,
        nullptr);
    const int closed = sqlite3_close(handle);
    REQUIRE(inserted == SQLITE_OK);
    REQUIRE(closed == SQLITE_OK);

    for (const std::string table : {"experiments", "solves"}) {
        const bool experiments = table == "experiments";
        for (const std::string format : {"csv", "json"}) {
            const auto run = run_cli("export --db " + quote(database) + " --table " + table + " --format " + format +
                                     " --out " + quote(output) + " --quiet");
            REQUIRE(run.exit_code == 0);
            std::ifstream file(output, std::ios::binary);
            REQUIRE(file.good());
            std::string line;
            std::size_t rows = 0;
            if (format == "csv") {
                REQUIRE(static_cast<bool>(std::getline(file, line)));
            }
            const std::string field = experiments ? "\"id\": \"" : "\"experiment_id\": \"";
            bool ordered = true;
            while (std::getline(file, line)) {
                if (format == "json" && line.find(field) == std::string::npos) {
                    continue;
                }
                if (rows > 100000) {
                    ordered = false;
                    break;
                }
                const auto digits = std::to_string(experiments ? 100000 - rows : rows);
                const std::string id = "exp-" + std::string(6 - digits.size(), '0') + digits;
                ordered = ordered && (format == "csv" ? line.starts_with(id + ",")
                                                      : line.find(field + id + "\"") != std::string::npos);
                ++rows;
            }
            CHECK(ordered);
            CHECK_EQ(rows, std::size_t{100001});
        }
    }

    // The full payload is still materialized before publication, so a failed
    // final close cannot honestly be reported as a successful export.
#if defined(__linux__)
    if (std::filesystem::exists("/dev/full")) {
        const auto failed = run_cli("export --db " + quote(database) + " --table solves --format csv --out /dev/full");
        CHECK(failed.exit_code != 0);
        CHECK(failed.output.find("wrote ") == std::string::npos);
    }
#endif
    for (const auto& path : {database, database + "-wal", database + "-shm", output}) {
        std::filesystem::remove(path, error);
    }
}

ABYSS_TEST(cli_export_refuses_source_database_and_sidecar_aliases) {
    namespace fs = std::filesystem;
    const auto root = fs::path(temp_database("abyss-export-alias-fixtures"));
    REQUIRE(fs::create_directory(root));
    struct Cleanup {
        fs::path root;
        ~Cleanup() {
            std::error_code error;
            fs::remove_all(root, error);
        }
    } cleanup{root};
    const auto database = root / "runs.db";
    {
        auto store = abyss::data::Database::open(database.string());
        REQUIRE(store.schema_version() == abyss::data::kSchemaVersion);
        abyss::data::Experiment record;
        record.id = "retained";
        record.name = "export-fixture";
        record.kind = "solve";
        store.record(record);
    }
    const auto read_file = [](const fs::path& path) {
        std::ifstream input(path, std::ios::binary);
        REQUIRE(input.good());
        std::ostringstream bytes;
        bytes << input.rdbuf();
        return bytes.str();
    };
    const auto original = read_file(database);
    REQUIRE(!original.empty());
    const auto refuse = [&](const fs::path& source, const fs::path& output) {
        for (const std::string format : {"csv", "json"}) {
            const auto run = run_cli("export --db " + quote(source.string()) + " --table experiments --format " +
                                     format + " --out " + quote(output.string()));
            CHECK(run.exit_code != 0);
            CHECK(run.output.find("wrote ") == std::string::npos);
            CHECK_EQ(read_file(database), original);
        }
    };
    refuse(database, database);
    refuse(database, root / "." / "runs.db");
    const auto new_db = root / "not-yet-created.db";
    refuse(new_db, new_db);
    CHECK(!fs::exists(new_db));
    for (const std::string suffix : {"-wal", "-shm", "-journal"}) {
        const auto sidecar = fs::path(database.string() + suffix);
        REQUIRE(!fs::exists(sidecar));
        refuse(database, sidecar);
        CHECK(!fs::exists(sidecar));
        // A pre-existing sidecar must not be truncated, and rejection
        // must happen before SQLite opens or recovers it.
        {
            std::ofstream file(sidecar, std::ios::binary);
            file << "retained sidecar";
            REQUIRE(file.good());
        }
        refuse(database, sidecar);
        CHECK_EQ(read_file(sidecar), std::string("retained sidecar"));
        REQUIRE(fs::remove(sidecar));
    }
    std::error_code error;
    const auto hard = root / "hardlink.db";
    fs::create_hard_link(database, hard, error);
    if (!error) {
        refuse(database, hard);
        REQUIRE(fs::equivalent(database, hard));
        REQUIRE(fs::remove(hard));
    }
    const auto symbolic = root / "symlink.db";
    error.clear();
    fs::create_symlink(database, symbolic, error);
    if (!error) {
        refuse(database, symbolic);
        refuse(symbolic, database);
        refuse(symbolic, fs::path(database.string() + "-wal"));
        refuse(symbolic, fs::path(symbolic.string() + "-journal"));
        REQUIRE(fs::is_symlink(symbolic));
        REQUIRE(fs::remove(symbolic));
        const auto missing_sidecar = fs::path(database.string() + "-journal");
        REQUIRE(!fs::exists(missing_sidecar));
        fs::create_symlink(missing_sidecar, symbolic, error);
        REQUIRE(!error);
        refuse(database, symbolic);
        CHECK(!fs::exists(missing_sidecar));
        CHECK(fs::is_symlink(symbolic));
        REQUIRE(fs::remove(symbolic));
    }
    const auto output = root / "report.json";
    const auto exported = run_cli("export --db " + quote(database.string()) +
                                  " --table experiments --format json --out " + quote(output.string()));
    REQUIRE(exported.exit_code == 0);
    const auto document = parse_json(read_file(output));
    REQUIRE(document.size() == 1);
    CHECK_EQ(document.items()[0].string_at("id"), std::string("retained"));
    CHECK_EQ(read_file(database), original);
}

ABYSS_TEST(cli_exports_stage_complete_payload_before_replacing_ordinary_file) {
    namespace fs = std::filesystem;
    const auto root = fs::path(temp_database("abyss-export-stage-fixtures"));
    REQUIRE(fs::create_directory(root));
    struct Cleanup {
        fs::path root;
        ~Cleanup() {
            std::error_code error;
            fs::remove_all(root, error);
        }
    } cleanup{root};
    const auto database = root / "runs.db";
    {
        auto store = abyss::data::Database::open(database.string());
        abyss::data::Experiment record;
        record.id = "stage-fixture";
        record.name = std::string(600000, 'x');
        record.kind = "solve";
        store.record(record);
    }
    const auto output = root / "report output";
    const auto prior = std::string("retained old export");
    const auto read_file = [](const fs::path& path) {
        std::ifstream input(path, std::ios::binary);
        REQUIRE(input.good());
        std::ostringstream bytes;
        bytes << input.rdbuf();
        return bytes.str();
    };
    const auto write_prior = [&] {
        std::ofstream file(output, std::ios::binary | std::ios::trunc);
        file << prior;
        file.close();
        REQUIRE(file.good());
    };
    const auto no_stages = [&] {
        for (const auto& entry : fs::directory_iterator(root)) {
            CHECK(!entry.path().filename().string().starts_with(".abyss-export-"));
        }
    };
    const auto command = [&](const std::string& format, const fs::path& path) {
        return "export --db " + quote(database.string()) + " --table experiments --format " + format + " --out " +
               quote(path.string());
    };
    for (const std::string format : {"csv", "json"}) {
        write_prior();
        const auto expected =
            run_cli("export --db " + quote(database.string()) + " --table experiments --format " + format);
        REQUIRE(expected.exit_code == 0);
        REQUIRE(expected.output.size() > 600000);
#if defined(__linux__)
        // Ignore SIGXFSZ in the child so the kernel's short write is
        // returned to the staged file stream and normal cleanup runs.
        const auto failed = run_cli(command(format, output), "ulimit -f 256; trap '' XFSZ; ");
        CHECK(failed.exit_code != 0);
        CHECK(failed.output.find("wrote ") == std::string::npos);
        if (failed.output.find("cannot finish staging export") == std::string::npos) {
            ABYSS_FAIL("unexpected limited export result: " << failed.output);
        }
        CHECK_EQ(read_file(output), prior);
        no_stages();
        REQUIRE(fs::remove(output));
        const auto absent_failed = run_cli(command(format, output), "ulimit -f 256; trap '' XFSZ; ");
        CHECK(absent_failed.exit_code != 0);
        CHECK(absent_failed.output.find("cannot finish staging export") != std::string::npos);
        CHECK(!fs::exists(output));
        no_stages();
        write_prior();
#endif
        const auto alias = root / "other link";
        std::error_code error;
        fs::create_hard_link(output, alias, error);
        const bool linked = !error;
#if !defined(_WIN32)
        const auto mode = fs::perms::owner_read | fs::perms::owner_write | fs::perms::group_read;
        fs::permissions(output, mode, fs::perm_options::replace);
#endif
        const auto success = run_cli(command(format, output));
        REQUIRE(success.exit_code == 0);
        CHECK_EQ(read_file(output), expected.output);
#if !defined(_WIN32)
        CHECK_EQ(fs::status(output).permissions(), mode);
#endif
        if (linked) {
            // Rename replaces the named entry rather than mutating its
            // former inode, so independent hard links retain old bytes.
            CHECK_EQ(read_file(alias), prior);
            REQUIRE(!fs::equivalent(output, alias));
            REQUIRE(fs::remove(alias));
        }
        no_stages();
        REQUIRE(fs::remove(output));
        REQUIRE(run_cli(command(format, output)).exit_code == 0);
        CHECK_EQ(read_file(output), expected.output);
        no_stages();
    }

    // Existing ordinary read-only files, symlinks and special entries
    // must not be replaced or followed, even if directory access allows it.
    write_prior();
    const auto original_permissions = fs::status(output).permissions();
    fs::permissions(
        output, fs::perms::owner_write | fs::perms::group_write | fs::perms::others_write, fs::perm_options::remove);
    for (const std::string format : {"csv", "json"}) {
        CHECK(run_cli(command(format, output)).exit_code != 0);
        CHECK_EQ(read_file(output), prior);
    }
    fs::permissions(output, original_permissions, fs::perm_options::replace);
    const auto directory = root / "directory";
    REQUIRE(fs::create_directory(directory));
    CHECK(run_cli(command("csv", directory)).exit_code != 0);
    CHECK(fs::is_directory(directory));
    CHECK(run_cli(command("json", root / "missing parent" / "report")).exit_code != 0);
    CHECK(!fs::exists(root / "missing parent"));
    const auto symbolic = root / "symbolic";
    std::error_code error;
    fs::create_symlink(output, symbolic, error);
    if (!error) {
        for (const std::string format : {"csv", "json"}) {
            CHECK(run_cli(command(format, symbolic)).exit_code != 0);
            CHECK(fs::is_symlink(symbolic));
            CHECK_EQ(read_file(output), prior);
        }
    }
    no_stages();
}

ABYSS_TEST(cli_inspection_rejects_lossy_invalid_renderings) {
    auto state = abyss::core::CubieCube::solved();
    state.co[0] = 3;
    const std::string spec = abyss::core::to_hex(state);
    const auto inspection = run_cli("inspect --state " + spec + " --json");
    CHECK_EQ(inspection.exit_code, 0);
    const auto report = parse_json(inspection.output);
    CHECK_EQ(report.string_at("status"), std::string("invalid"));
    CHECK_EQ(report.string_at("hex"), spec);
    CHECK(report.find("facelets")->is_null());
    CHECK(report.find("net")->is_null());
    CHECK(report.find("issues")->size() > 0);
    const auto validation = run_cli("validate --state " + spec + " --json");
    CHECK_EQ(validation.exit_code, 3);
    const auto validated = parse_json(validation.output);
    CHECK(validated.find("facelets")->is_null());
    CHECK(validated.find("state")->find("facelets")->is_null());
    CHECK_EQ(validated.find("state")->string_at("hex"), spec);
    const auto text = run_cli("inspect --state " + spec);
    CHECK_EQ(text.exit_code, 0);
    CHECK(text.output.find("unavailable") != std::string::npos);
    CHECK(text.output.find("corner orientation out of range") != std::string::npos);
    CHECK(text.output.find("LLL FFF RRR BBB") == std::string::npos);
}

ABYSS_TEST(cli_replay_rejects_invalid_orientation_before_a_move) {
    const auto sequence = abyss::core::parse_move_sequence("R");
    REQUIRE(sequence.has_value());
    auto state = abyss::core::from_moves(*sequence);
    state.co[0] = static_cast<std::uint8_t>(state.co[0] + 3);
    const auto replay = run_cli("replay --state " + abyss::core::to_hex(state) + " --moves " + quote("R'") + " --json");
    CHECK_EQ(replay.exit_code, 3);
    CHECK(replay.output.empty());
    auto unreachable = abyss::core::CubieCube::solved();
    unreachable.co[0] = 1;
    const auto valid_replay = run_cli("replay --state " + abyss::core::to_hex(unreachable) + " --moves R --json");
    CHECK_EQ(valid_replay.exit_code, 1);
    CHECK_EQ(parse_json(valid_replay.output).find("steps")->size(), static_cast<std::size_t>(1));
}
