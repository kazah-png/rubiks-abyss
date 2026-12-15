# Third-party code

## SQLite (`sqlite/sqlite3.c`, `sqlite3.h`, `sqlite3ext.h`)

* Version: 3.45.1 (amalgamation, 2024-01-30).
* License: public domain (<https://www.sqlite.org/copyright.html>).
* Why vendored: the build must work offline and reproducibly; a package manager
  dependency on SQLite would make CI and user builds sensitive to system versions.
* How used: `abyss_sqlite` static target, compiled with `SQLITE_OMIT_LOAD_EXTENSION`,
  `SQLITE_THREADSAFE=1`, `SQLITE_DQS=0`. The experiment store is the only consumer.

Updating: replace the three files with a newer amalgamation, bump the schema version if
the DDL changes, and run the data tests.

## Everything else

No other third-party code is vendored. The JSON implementation, the test harness, the
rasteriser and the cube engine are part of this repository and carry the project
license.
