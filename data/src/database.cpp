// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors

#include "abyss/data/database.hpp"

#include <filesystem>
#include <limits>
#include <stdexcept>
#include <utility>

#include "abyss/data/schema_sql.hpp"
#include "sqlite3.h"

namespace abyss::data {
namespace {

//! Thin statement wrapper: binds by index, steps, and turns errors into exceptions.
class Statement {
public:
    Statement(sqlite3* database, const char* sql) : database_(database) {
        if (sqlite3_prepare_v2(database, sql, -1, &statement_, nullptr) != SQLITE_OK) {
            throw DatabaseError(std::string("sqlite prepare failed: ") + sqlite3_errmsg(database));
        }
    }
    ~Statement() {
        if (statement_ != nullptr) {
            sqlite3_finalize(statement_);
        }
    }
    Statement(const Statement&) = delete;
    Statement& operator=(const Statement&) = delete;

    void bind(int index, std::int64_t value) {
        if (sqlite3_bind_int64(statement_, index, value) != SQLITE_OK) {
            throw_error("bind int");
        }
    }
    void bind(int index, double value) {
        if (sqlite3_bind_double(statement_, index, value) != SQLITE_OK) {
            throw_error("bind double");
        }
    }
    void bind(int index, const std::string& value) {
        if (sqlite3_bind_text(statement_, index, value.c_str(), static_cast<int>(value.size()), SQLITE_TRANSIENT) !=
            SQLITE_OK) {
            throw_error("bind text");
        }
    }
    bool step() {
        const int code = sqlite3_step(statement_);
        if (code == SQLITE_ROW) {
            return true;
        }
        if (code == SQLITE_DONE) {
            return false;
        }
        throw_error("step");
    }
    [[nodiscard]] std::string text(int column) const {
        const auto* value = sqlite3_column_text(statement_, column);
        if (value == nullptr) {
            return {};
        }
        // Query the byte count after requesting UTF-8, as SQLite specifies.
        // TEXT can contain NULs before its terminating byte.
        const int bytes = sqlite3_column_bytes(statement_, column);
        return std::string(reinterpret_cast<const char*>(value), static_cast<std::size_t>(bytes));
    }
    [[nodiscard]] std::int64_t integer(int column) const { return sqlite3_column_int64(statement_, column); }
    [[nodiscard]] double real(int column) const { return sqlite3_column_double(statement_, column); }

private:
    [[noreturn]] void throw_error(const char* what) {
        throw DatabaseError(std::string("sqlite ") + what + " failed: " + sqlite3_errmsg(database_));
    }

    sqlite3* database_ = nullptr;
    sqlite3_stmt* statement_ = nullptr;
};

// SQLite interprets a negative LIMIT as unlimited. Only an explicit nullopt
// should request that form, never an overflowing size_t conversion.
std::int64_t sqlite_limit(std::optional<std::size_t> limit) {
    if (!limit.has_value()) {
        return -1;
    }
    return std::in_range<std::int64_t>(*limit) ? static_cast<std::int64_t>(*limit)
                                               : std::numeric_limits<std::int64_t>::max();
}

void execute(sqlite3* database, const char* sql) {
    char* message = nullptr;
    if (sqlite3_exec(database, sql, nullptr, nullptr, &message) != SQLITE_OK) {
        const std::string text = message == nullptr ? "unknown error" : message;
        sqlite3_free(message);
        throw DatabaseError("sqlite exec failed: " + text);
    }
}

}  // namespace

struct Database::Impl {
    sqlite3* handle = nullptr;
    std::string path;

    ~Impl() {
        if (handle != nullptr) {
            sqlite3_close(handle);
        }
    }
};

Database::Database(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
Database::Database(Database&&) noexcept = default;
Database& Database::operator=(Database&&) noexcept = default;
Database::~Database() = default;

const std::string& Database::path() const noexcept {
    return impl_->path;
}

Database Database::open(const std::string& path) {
    auto impl = std::make_unique<Impl>();
    impl->path = path;
    if (path != ":memory:" && !path.empty()) {
        std::error_code error;
        const auto parent = std::filesystem::path(path).parent_path();
        if (!parent.empty()) {
            std::filesystem::create_directories(parent, error);
        }
    }
    const int flags = SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX;
    if (sqlite3_open_v2(path.c_str(), &impl->handle, flags, nullptr) != SQLITE_OK) {
        const std::string message = impl->handle == nullptr ? "unknown error" : sqlite3_errmsg(impl->handle);
        throw DatabaseError("cannot open database '" + path + "': " + message);
    }
    execute(impl->handle, "PRAGMA foreign_keys = ON;");
    execute(impl->handle, "PRAGMA journal_mode = WAL;");
    execute(impl->handle, kSchemaSql);
    return Database(std::move(impl));
}

int Database::schema_version() const {
    Statement statement(impl_->handle, "SELECT value FROM schema_meta WHERE key = 'schema_version'");
    if (statement.step()) {
        return static_cast<int>(std::stoi(statement.text(0)));
    }
    return 0;
}

void Database::record(const Experiment& experiment) {
    // REPLACE deletes the existing parent row and triggers ON DELETE CASCADE
    // on its solves. Update the row in place instead.
    Statement statement(impl_->handle,
                        "INSERT INTO experiments (id, name, kind, algorithm, metric, seed, "
                        "software_version, environment, started_at, duration_seconds, status, config_json, "
                        "result_json) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?) "
                        "ON CONFLICT(id) DO UPDATE SET name=excluded.name, kind=excluded.kind, "
                        "algorithm=excluded.algorithm, metric=excluded.metric, seed=excluded.seed, "
                        "software_version=excluded.software_version, environment=excluded.environment, "
                        "started_at=excluded.started_at, duration_seconds=excluded.duration_seconds, "
                        "status=excluded.status, config_json=excluded.config_json, result_json=excluded.result_json");
    statement.bind(1, experiment.id);
    statement.bind(2, experiment.name);
    statement.bind(3, experiment.kind);
    statement.bind(4, experiment.algorithm);
    statement.bind(5, experiment.metric);
    statement.bind(6, experiment.seed);
    statement.bind(7, experiment.software_version);
    statement.bind(8, experiment.environment);
    statement.bind(9, experiment.started_at);
    statement.bind(10, experiment.duration_seconds);
    statement.bind(11, experiment.status);
    statement.bind(12, experiment.config.dump(0));
    statement.bind(13, experiment.result.dump(0));
    statement.step();
}

void Database::record(const SolveRecord& solve) {
    Statement statement(impl_->handle,
                        "INSERT INTO solves (experiment_id, state_hex, state_facelets, algorithm, metric, "
                        "solution, solution_length, status, nodes_expanded, nodes_generated, "
                        "heuristic_evaluations, elapsed_seconds, verified) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, "
                        "?, ?, ?)");
    statement.bind(1, solve.experiment_id);
    statement.bind(2, solve.state_hex);
    statement.bind(3, solve.state_facelets);
    statement.bind(4, solve.algorithm);
    statement.bind(5, solve.metric);
    statement.bind(6, solve.solution);
    statement.bind(7, solve.solution_length);
    statement.bind(8, solve.status);
    statement.bind(9, static_cast<std::int64_t>(solve.nodes_expanded));
    statement.bind(10, static_cast<std::int64_t>(solve.nodes_generated));
    statement.bind(11, static_cast<std::int64_t>(solve.heuristic_evaluations));
    statement.bind(12, solve.elapsed_seconds);
    statement.bind(13, static_cast<std::int64_t>(solve.verified ? 1 : 0));
    statement.step();
}

void Database::remember_state(const std::string& hex, const std::string& facelets, const std::string& source) {
    Statement statement(impl_->handle,
                        "INSERT OR IGNORE INTO states (hex, facelets, source, added_at) VALUES (?, ?, ?, ?)");
    statement.bind(1, hex);
    statement.bind(2, facelets);
    statement.bind(3, source);
    statement.bind(4, utc_timestamp());
    statement.step();
}

std::vector<Experiment> Database::experiments(std::optional<std::size_t> limit) const {
    Statement statement(impl_->handle,
                        "SELECT id, name, kind, algorithm, metric, seed, software_version, environment, started_at, "
                        "duration_seconds, status, config_json, result_json FROM experiments "
                        "ORDER BY started_at DESC, id DESC LIMIT ?");
    statement.bind(1, sqlite_limit(limit));
    std::vector<Experiment> records;
    while (statement.step()) {
        Experiment record;
        record.id = statement.text(0);
        record.name = statement.text(1);
        record.kind = statement.text(2);
        record.algorithm = statement.text(3);
        record.metric = statement.text(4);
        record.seed = statement.text(5);
        record.software_version = statement.text(6);
        record.environment = statement.text(7);
        record.started_at = statement.text(8);
        record.duration_seconds = statement.real(9);
        record.status = statement.text(10);
        record.config = json::Value::parse(statement.text(11)).value_or(json::Value::object());
        record.result = json::Value::parse(statement.text(12)).value_or(json::Value::object());
        records.push_back(std::move(record));
    }
    return records;
}

std::vector<SolveRecord> Database::solves(const std::string& experiment_id, std::optional<std::size_t> limit) const {
    const char* sql_with_filter =
        "SELECT experiment_id, state_hex, state_facelets, algorithm, metric, solution, solution_length, status, "
        "nodes_expanded, nodes_generated, heuristic_evaluations, elapsed_seconds, verified FROM solves "
        "WHERE experiment_id = ? ORDER BY id LIMIT ?";
    const char* sql_all =
        "SELECT experiment_id, state_hex, state_facelets, algorithm, metric, solution, solution_length, status, "
        "nodes_expanded, nodes_generated, heuristic_evaluations, elapsed_seconds, verified FROM solves "
        "ORDER BY id LIMIT ?";
    Statement statement(impl_->handle, experiment_id.empty() ? sql_all : sql_with_filter);
    int index = 1;
    if (!experiment_id.empty()) {
        statement.bind(index++, experiment_id);
    }
    statement.bind(index, sqlite_limit(limit));

    std::vector<SolveRecord> records;
    while (statement.step()) {
        SolveRecord record;
        record.experiment_id = statement.text(0);
        record.state_hex = statement.text(1);
        record.state_facelets = statement.text(2);
        record.algorithm = statement.text(3);
        record.metric = statement.text(4);
        record.solution = statement.text(5);
        record.solution_length = statement.integer(6);
        record.status = statement.text(7);
        record.nodes_expanded = static_cast<std::uint64_t>(statement.integer(8));
        record.nodes_generated = static_cast<std::uint64_t>(statement.integer(9));
        record.heuristic_evaluations = static_cast<std::uint64_t>(statement.integer(10));
        record.elapsed_seconds = statement.real(11);
        record.verified = statement.integer(12) != 0;
        records.push_back(std::move(record));
    }
    return records;
}

std::uint64_t Database::count(const std::string& table) const {
    if (table != "experiments" && table != "solves" && table != "states") {
        throw DatabaseError("unknown table '" + table + "'");
    }
    const std::string sql = "SELECT COUNT(*) FROM " + table;
    Statement statement(impl_->handle, sql.c_str());
    if (statement.step()) {
        return static_cast<std::uint64_t>(statement.integer(0));
    }
    return 0;
}

json::Value Database::summary() const {
    json::Value summary = json::Value::object();
    summary["schema_version"] = schema_version();
    summary["experiments"] = static_cast<std::size_t>(count("experiments"));
    summary["solves"] = static_cast<std::size_t>(count("solves"));
    summary["states"] = static_cast<std::size_t>(count("states"));

    json::Value per_algorithm = json::Value::array();
    // Rank each numeric column independently, within the full algorithm
    // group. Select the two middle ranks (one for odd-sized groups) in the
    // same aggregate statement as the existing statistics. SQLite 3.45
    // supports window functions; no optional percentile extension or limited
    // materialisation through solves() is required.
    Statement statement(impl_->handle,
                        "WITH ranked AS (SELECT algorithm, solution_length, elapsed_seconds, verified, "
                        "COUNT(*) OVER (PARTITION BY algorithm) AS n, "
                        "ROW_NUMBER() OVER (PARTITION BY algorithm ORDER BY solution_length) AS length_rank, "
                        "ROW_NUMBER() OVER (PARTITION BY algorithm ORDER BY elapsed_seconds) AS time_rank "
                        "FROM solves) "
                        "SELECT algorithm, COUNT(*), AVG(solution_length), MIN(solution_length), "
                        "MAX(solution_length), AVG(elapsed_seconds), SUM(verified), "
                        "AVG(CASE WHEN length_rank IN ((n-1)/2+1, n/2+1) THEN solution_length END), "
                        "AVG(CASE WHEN time_rank IN ((n-1)/2+1, n/2+1) THEN elapsed_seconds END) "
                        "FROM ranked GROUP BY algorithm ORDER BY algorithm");
    while (statement.step()) {
        json::Value row = json::Value::object();
        row["algorithm"] = statement.text(0);
        row["runs"] = static_cast<std::size_t>(statement.integer(1));
        row["mean_length"] = statement.real(2);
        row["min_length"] = static_cast<std::size_t>(statement.integer(3));
        row["max_length"] = static_cast<std::size_t>(statement.integer(4));
        row["mean_seconds"] = statement.real(5);
        row["verified"] = static_cast<std::size_t>(statement.integer(6));
        row["median_length"] = statement.real(7);
        row["median_seconds"] = statement.real(8);
        per_algorithm.push(std::move(row));
    }
    summary["algorithms"] = std::move(per_algorithm);
    return summary;
}

std::string default_database_path(const std::string& directory) {
    return (std::filesystem::path(directory) / "abyss-research.db").string();
}

}  // namespace abyss::data
