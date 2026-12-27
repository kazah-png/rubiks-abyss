// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//
// SQLite-backed experiment store.
//
// The store is deliberately boring: one schema (data/schema/schema.sql), plain
// SQL, prepared statements, no ORM. Records are written inside a transaction per
// call so a crash cannot leave half a row of an experiment.

#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "abyss/data/records.hpp"
#include "abyss/json.hpp"

namespace abyss::data {

//! Thrown when the store cannot be opened or a statement fails.
class DatabaseError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

class Database {
public:
    //! Opens (and creates or migrates) the database at `path`.
    static Database open(const std::string& path);

    Database(Database&&) noexcept;
    Database& operator=(Database&&) noexcept;
    ~Database();

    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    [[nodiscard]] const std::string& path() const noexcept;
    [[nodiscard]] int schema_version() const;

    //! Inserts or updates experiment metadata by id, preserving existing solve rows.
    void record(const Experiment& experiment);
    //! Inserts a solve row (the experiment must already exist or be inserted by the caller).
    void record(const SolveRecord& solve);
    //! Stores a canonical state for later reuse by datasets and regression tests.
    void remember_state(const std::string& hex, const std::string& facelets, const std::string& source);

    //! Bounded retrieval by default; std::nullopt explicitly requests all rows.
    [[nodiscard]] std::vector<Experiment> experiments(std::optional<std::size_t> limit = 100) const;
    [[nodiscard]] std::vector<SolveRecord> solves(const std::string& experiment_id = {},
                                                  std::optional<std::size_t> limit = 1000) const;
    [[nodiscard]] std::uint64_t count(const std::string& table) const;

    //! Aggregate report over all solve rows: counts, mean/median length and seconds per algorithm.
    [[nodiscard]] json::Value summary() const;

private:
    struct Impl;
    explicit Database(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

//! Convenience: a database path inside a directory, creating the directory if needed.
std::string default_database_path(const std::string& directory);

}  // namespace abyss::data
