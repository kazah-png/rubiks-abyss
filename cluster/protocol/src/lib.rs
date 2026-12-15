// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//! Rubik's Abyss cluster protocol (version 1).
//!
//! The protocol is deliberately boring: UTF-8 lines, tab separated fields, one
//! message per line. That makes it debuggable with `telnet`, diffable in logs and
//! implementable in any language. See docs/distributed_computing/protocol.md.
//!
//! ```text
//! worker  -> coordinator : HELLO     <worker_id> <capacity>
//! coordinator -> worker  : TASK      <task_id> <algorithm> <max_depth> <attempt> <state_hex>
//! worker  -> coordinator : RESULT    <task_id> <worker_id> <status> <length> <verified> <seconds> <moves>
//! worker  -> coordinator : HEARTBEAT <worker_id>
//! coordinator -> worker  : BYE
//! either  -> either      : ERROR     <message>
//! ```

use std::fmt;

pub const PROTOCOL_VERSION: &str = "abyss-cluster/1";

#[derive(Debug, Clone, PartialEq)]
pub struct Task {
    pub task_id: u64,
    pub algorithm: String,
    pub max_depth: u32,
    pub attempt: u32,
    pub state_hex: String,
}

#[derive(Debug, Clone, PartialEq)]
pub struct TaskResult {
    pub task_id: u64,
    pub worker_id: String,
    pub status: String,
    pub length: i64,
    pub verified: bool,
    pub seconds: f64,
    pub moves: String,
}

#[derive(Debug, Clone, PartialEq)]
pub enum Message {
    Hello { worker_id: String, capacity: u32 },
    Task(Task),
    Result(TaskResult),
    Heartbeat { worker_id: String },
    Bye,
    Error { message: String },
}

#[derive(Debug, Clone, PartialEq)]
pub struct ProtocolError(pub String);

impl fmt::Display for ProtocolError {
    fn fmt(&self, formatter: &mut fmt::Formatter<'_>) -> fmt::Result {
        write!(formatter, "protocol error: {}", self.0)
    }
}

impl std::error::Error for ProtocolError {}

fn field<'a>(fields: &'a [&'a str], index: usize, what: &str) -> Result<&'a str, ProtocolError> {
    fields
        .get(index)
        .copied()
        .ok_or_else(|| ProtocolError(format!("missing {} field", what)))
}

fn parse_u64(text: &str, what: &str) -> Result<u64, ProtocolError> {
    text.parse::<u64>()
        .map_err(|_| ProtocolError(format!("invalid {} '{}'", what, text)))
}

impl Message {
    /// Encodes the message as a single line (no trailing newline).
    pub fn encode(&self) -> String {
        match self {
            Message::Hello { worker_id, capacity } => format!("HELLO\t{}\t{}", worker_id, capacity),
            Message::Task(task) => format!(
                "TASK\t{}\t{}\t{}\t{}\t{}",
                task.task_id, task.algorithm, task.max_depth, task.attempt, task.state_hex
            ),
            Message::Result(result) => format!(
                "RESULT\t{}\t{}\t{}\t{}\t{}\t{:.6}\t{}",
                result.task_id, result.worker_id, result.status, result.length, result.verified,
                result.seconds, result.moves
            ),
            Message::Heartbeat { worker_id } => format!("HEARTBEAT\t{}", worker_id),
            Message::Bye => "BYE".to_string(),
            Message::Error { message } => format!("ERROR\t{}", message.replace('\n', " ")),
        }
    }

    /// Decodes one line. Unknown kinds and malformed fields are rejected rather
    /// than guessed at, so a protocol mismatch can never be silently misread.
    pub fn decode(line: &str) -> Result<Message, ProtocolError> {
        let line = line.trim_end_matches(['\r', '\n']);
        let fields: Vec<&str> = line.split('\t').collect();
        let kind = field(&fields, 0, "kind")?;
        match kind {
            "HELLO" => Ok(Message::Hello {
                worker_id: field(&fields, 1, "worker_id")?.to_string(),
                capacity: field(&fields, 2, "capacity")?
                    .parse::<u32>()
                    .map_err(|_| ProtocolError("invalid capacity".to_string()))?,
            }),
            "TASK" => Ok(Message::Task(Task {
                task_id: parse_u64(field(&fields, 1, "task_id")?, "task id")?,
                algorithm: field(&fields, 2, "algorithm")?.to_string(),
                max_depth: field(&fields, 3, "max_depth")?
                    .parse::<u32>()
                    .map_err(|_| ProtocolError("invalid max_depth".to_string()))?,
                attempt: field(&fields, 4, "attempt")?
                    .parse::<u32>()
                    .map_err(|_| ProtocolError("invalid attempt".to_string()))?,
                state_hex: field(&fields, 5, "state_hex")?.to_string(),
            })),
            "RESULT" => Ok(Message::Result(TaskResult {
                task_id: parse_u64(field(&fields, 1, "task_id")?, "task id")?,
                worker_id: field(&fields, 2, "worker_id")?.to_string(),
                status: field(&fields, 3, "status")?.to_string(),
                length: field(&fields, 4, "length")?
                    .parse::<i64>()
                    .map_err(|_| ProtocolError("invalid length".to_string()))?,
                verified: field(&fields, 5, "verified")? == "true",
                seconds: field(&fields, 6, "seconds")?
                    .parse::<f64>()
                    .map_err(|_| ProtocolError("invalid seconds".to_string()))?,
                moves: fields.get(7).copied().unwrap_or("").to_string(),
            })),
            "HEARTBEAT" => Ok(Message::Heartbeat {
                worker_id: field(&fields, 1, "worker_id")?.to_string(),
            }),
            "BYE" => Ok(Message::Bye),
            "ERROR" => Ok(Message::Error {
                message: fields.get(1).copied().unwrap_or("").to_string(),
            }),
            other => Err(ProtocolError(format!("unknown message kind '{}'", other))),
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn hello_round_trips() {
        let message = Message::Hello { worker_id: "w1".into(), capacity: 4 };
        assert_eq!(Message::decode(&message.encode()).unwrap(), message);
    }

    #[test]
    fn task_round_trips_with_spaces_in_moves() {
        let task = Task {
            task_id: 42,
            algorithm: "kociemba".into(),
            max_depth: 24,
            attempt: 2,
            state_hex: "cx1:00ff".into(),
        };
        assert_eq!(Message::decode(&Message::Task(task.clone()).encode()).unwrap(), Message::Task(task));
    }

    #[test]
    fn result_round_trips_and_keeps_move_list() {
        let result = TaskResult {
            task_id: 7,
            worker_id: "worker-a".into(),
            status: "solved".into(),
            length: 19,
            verified: true,
            seconds: 0.25,
            moves: "R U R' U'".into(),
        };
        let decoded = Message::decode(&Message::Result(result.clone()).encode()).unwrap();
        assert_eq!(decoded, Message::Result(result));
    }

    #[test]
    fn malformed_messages_are_rejected() {
        assert!(Message::decode("").is_err());
        assert!(Message::decode("WHAT\t1").is_err());
        assert!(Message::decode("TASK\tx").is_err());
        assert!(Message::decode("HELLO\tw1").is_err());
    }

    #[test]
    fn error_messages_never_contain_newlines() {
        let message = Message::Error { message: "bad\nthing".into() };
        assert!(!message.encode().contains('\n'));
    }
}

mod runner;

pub use runner::{json_bool, json_number, json_string, Runner};
