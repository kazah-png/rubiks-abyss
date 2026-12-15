// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//! Task execution shared by the worker service and the coordinator's local mode.
//!
//! The mathematical work always happens in the `abyss` executable: this crate
//! never re-implements the cube. A task is solved through `abyss solve --json`,
//! then the returned sequence is *independently* replayed through
//! `abyss replay`, which re-applies every move in the engine. A result is only
//! marked verified when both agree.

use crate::{Task, TaskResult};
use std::path::{Path, PathBuf};
use std::process::Command;
use std::time::Instant;

const QUOTE: char = '"';

#[derive(Debug, Clone)]
pub struct Runner {
    pub abyss_path: PathBuf,
    pub table_cache_dir: Option<PathBuf>,
}

/// Extracts a string member from a flat JSON document without a full parser.
/// The CLI emits a stable, machine-readable document for exactly this purpose.
pub fn json_string(document: &str, key: &str) -> Option<String> {
    let pattern = format!("{QUOTE}{key}{QUOTE}: {QUOTE}");
    let start = document.find(&pattern)? + pattern.len();
    let rest = &document[start..];
    let end = rest.find(QUOTE)?;
    Some(rest[..end].to_string())
}

pub fn json_number(document: &str, key: &str) -> Option<f64> {
    let pattern = format!("{QUOTE}{key}{QUOTE}: ");
    let start = document.find(&pattern)? + pattern.len();
    let rest = &document[start..];
    let end = rest.find(|c: char| c == ',' || c == '}')?;
    rest[..end].trim().parse::<f64>().ok()
}

pub fn json_bool(document: &str, key: &str) -> Option<bool> {
    let pattern = format!("{QUOTE}{key}{QUOTE}: ");
    let start = document.find(&pattern)? + pattern.len();
    Some(document[start..].starts_with("true"))
}

impl Runner {
    pub fn new(path: impl AsRef<Path>) -> Self {
        Self { abyss_path: path.as_ref().to_path_buf(), table_cache_dir: None }
    }

    fn base_command(&self) -> Command {
        let mut command = Command::new(&self.abyss_path);
        if let Some(cache) = &self.table_cache_dir {
            command.arg("--cache-dir").arg(cache);
        }
        command
    }

    /// Runs one task and returns its result. Engine failures are reported as a
    /// result with `verified == false` and the CLI status, never as a panic.
    pub fn run(&self, task: &Task, worker_id: &str) -> TaskResult {
        let started = Instant::now();
        let output = self
            .base_command()
            .arg("solve")
            .arg("--state")
            .arg(&task.state_hex)
            .arg("--algorithm")
            .arg(&task.algorithm)
            .arg("--max-depth")
            .arg(task.max_depth.to_string())
            .arg("--json")
            .output();

        let output = match output {
            Ok(output) => output,
            Err(error) => {
                return TaskResult {
                    task_id: task.task_id,
                    worker_id: worker_id.to_string(),
                    status: format!("spawn_error:{:?}", error.kind()),
                    length: -1,
                    verified: false,
                    seconds: started.elapsed().as_secs_f64(),
                    moves: String::new(),
                }
            }
        };

        let document = String::from_utf8_lossy(&output.stdout).to_string();
        let status = json_string(&document, "status").unwrap_or_else(|| "unknown".to_string());
        let moves = json_string(&document, "solution").unwrap_or_default();
        let length = json_number(&document, "length").map(|value| value as i64).unwrap_or(-1);
        let engine_verified = json_bool(&document, "verified").unwrap_or(false);

        // Independent check: replay the moves through the engine's replay path.
        let replay_verified = if moves.is_empty() {
            status == "already_solved"
        } else {
            self.base_command()
                .arg("replay")
                .arg("--state")
                .arg(&task.state_hex)
                .arg("--moves")
                .arg(&moves)
                .arg("--json")
                .output()
                .map(|outcome| outcome.status.success())
                .unwrap_or(false)
        };

        TaskResult {
            task_id: task.task_id,
            worker_id: worker_id.to_string(),
            status,
            length,
            verified: engine_verified && replay_verified,
            seconds: started.elapsed().as_secs_f64(),
            moves,
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn json_helpers_read_the_cli_document() {
        let document = "{\n  \"status\": \"solved\",\n  \"solution\": \"R U\",\n  \"length\": 2,\n  \"verified\": true\n}";
        assert_eq!(json_string(document, "status").unwrap(), "solved");
        assert_eq!(json_string(document, "solution").unwrap(), "R U");
        assert_eq!(json_number(document, "length").unwrap(), 2.0);
        assert!(json_bool(document, "verified").unwrap());
        assert!(json_string(document, "missing").is_none());
    }
}
