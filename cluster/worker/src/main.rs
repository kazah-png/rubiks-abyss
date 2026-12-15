// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//! Worker service: connects to a coordinator, executes tasks, returns results.
//!
//! The worker is intentionally stateless: it holds one connection, pulls one task
//! at a time and answers it. Killing a worker therefore loses no information -
//! the coordinator requeues whatever was in flight.

use abyss_protocol::{Message, Runner, TaskResult};
use std::env;
use std::io::{BufRead, BufReader, Write};
use std::net::TcpStream;
use std::path::PathBuf;
use std::time::Duration;

fn argument(args: &[String], flag: &str, fallback: &str) -> String {
    for (index, value) in args.iter().enumerate() {
        if value == flag && index + 1 < args.len() {
            return args[index + 1].clone();
        }
    }
    fallback.to_string()
}

fn main() -> std::io::Result<()> {
    let args: Vec<String> = env::args().collect();
    let coordinator = argument(&args, "--coordinator", "127.0.0.1:7878");
    let worker_id = argument(&args, "--id", "worker-1");
    let abyss = argument(&args, "--abyss", "./abyss");
    let cache_dir = argument(&args, "--cache-dir", "");

    let mut runner = Runner::new(PathBuf::from(&abyss));
    if !cache_dir.is_empty() {
        runner.table_cache_dir = Some(PathBuf::from(cache_dir));
    }

    let stream = TcpStream::connect(&coordinator)?;
    stream.set_read_timeout(Some(Duration::from_secs(30)))?;
    let mut writer = stream.try_clone()?;
    let mut reader = BufReader::new(stream);

    writeln!(writer, "{}", Message::Hello { worker_id: worker_id.clone(), capacity: 1 }.encode())?;
    writer.flush()?;

    let mut line = String::new();
    loop {
        line.clear();
        let read = reader.read_line(&mut line)?;
        if read == 0 {
            eprintln!("[{worker_id}] coordinator closed the connection");
            return Ok(());
        }
        match Message::decode(&line) {
            Ok(Message::Task(task)) => {
                let result: TaskResult = runner.run(&task, &worker_id);
                writeln!(writer, "{}", Message::Result(result).encode())?;
                writer.flush()?;
            }
            Ok(Message::Heartbeat { .. }) => {}
            Ok(Message::Bye) => {
                eprintln!("[{worker_id}] no work left, shutting down");
                return Ok(());
            }
            Ok(Message::Error { message }) => {
                eprintln!("[{worker_id}] coordinator error: {message}");
                return Err(std::io::Error::new(std::io::ErrorKind::Other, message));
            }
            Ok(other) => eprintln!("[{worker_id}] unexpected message: {other:?}"),
            Err(error) => {
                eprintln!("[{worker_id}] {error}");
                return Err(std::io::Error::new(std::io::ErrorKind::InvalidData, error.0));
            }
        }
    }
}
