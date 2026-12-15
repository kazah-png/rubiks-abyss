-- Rubik's Abyss experiment store, schema version 1.
--
-- The schema is embedded into the binary at configure time (see
-- data/CMakeLists.txt) so the DDL below is the single source of truth.
-- Every record keeps the information needed to reproduce a run: algorithm,
-- configuration, seed, software version, environment, inputs and outputs.

CREATE TABLE IF NOT EXISTS schema_meta (
    key   TEXT PRIMARY KEY,
    value TEXT NOT NULL
);

INSERT OR IGNORE INTO schema_meta (key, value) VALUES ('schema_version', '1');
INSERT OR IGNORE INTO schema_meta (key, value) VALUES ('created_by', 'rubiks-abyss');

CREATE TABLE IF NOT EXISTS experiments (
    id               TEXT PRIMARY KEY,
    name             TEXT NOT NULL,
    kind             TEXT NOT NULL,
    algorithm        TEXT NOT NULL,
    metric           TEXT NOT NULL,
    seed             TEXT NOT NULL,
    software_version TEXT NOT NULL,
    environment      TEXT NOT NULL,
    started_at       TEXT NOT NULL,
    duration_seconds REAL NOT NULL,
    status           TEXT NOT NULL,
    config_json      TEXT NOT NULL,
    result_json      TEXT NOT NULL
);

CREATE INDEX IF NOT EXISTS experiments_kind ON experiments(kind, started_at);
CREATE INDEX IF NOT EXISTS experiments_algorithm ON experiments(algorithm);

CREATE TABLE IF NOT EXISTS solves (
    id                    INTEGER PRIMARY KEY AUTOINCREMENT,
    experiment_id         TEXT NOT NULL,
    state_hex             TEXT NOT NULL,
    state_facelets        TEXT NOT NULL,
    algorithm             TEXT NOT NULL,
    metric                TEXT NOT NULL,
    solution              TEXT NOT NULL,
    solution_length       INTEGER NOT NULL,
    status                TEXT NOT NULL,
    nodes_expanded        INTEGER NOT NULL,
    nodes_generated       INTEGER NOT NULL,
    heuristic_evaluations INTEGER NOT NULL,
    elapsed_seconds       REAL NOT NULL,
    verified              INTEGER NOT NULL,
    FOREIGN KEY (experiment_id) REFERENCES experiments(id) ON DELETE CASCADE
);

CREATE INDEX IF NOT EXISTS solves_experiment ON solves(experiment_id);
CREATE INDEX IF NOT EXISTS solves_algorithm ON solves(algorithm, solution_length);
CREATE INDEX IF NOT EXISTS solves_verified ON solves(verified, algorithm);

CREATE TABLE IF NOT EXISTS states (
    hex      TEXT PRIMARY KEY,
    facelets TEXT NOT NULL,
    source   TEXT NOT NULL,
    added_at TEXT NOT NULL
);
