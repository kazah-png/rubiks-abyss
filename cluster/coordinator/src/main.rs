// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Rubik's Abyss contributors
//! Coordinator: hands tasks to workers, retries lost work, checkpoints results.
//!
//! Two modes:
//!   * `--local N` runs N in-process workers (no networking), the recommended
//!     first step and what the integration tests exercise;
//!   * default     listens for `abyss-worker` connections and dispatches tasks.
//!
//! Results are appended to the results file as they arrive, so an interrupted
//! experiment can be resumed by rerunning with the same files: completed task
//! ids are loaded and skipped.

use abyss_protocol::{Message, Runner, Task, TaskResult};
use std::collections::{HashMap, HashSet, VecDeque};
use std::env;
use std::fs::{File, OpenOptions};
use std::io::{BufRead, BufReader, BufWriter, Write};
use std::net::{TcpListener, TcpStream};
use std::path::{Path, PathBuf};
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant};

fn argument(args: &[String], flag: &str, fallback: &str) -> String {
    for (index, value) in args.iter().enumerate() {
        if value == flag && index + 1 < args.len() {
            return args[index + 1].clone();
        }
    }
    fallback.to_string()
}

/// Task file format: `<id>\t<algorithm>\t<state>\t<max_depth>`, `#` comments allowed.
fn load_tasks(path: &Path) -> std::io::Result<Vec<Task>> {
    let file = File::open(path)?;
    let mut tasks = Vec::new();
    for (number, line) in BufReader::new(file).lines().enumerate() {
        let line = line?;
        let trimmed = line.trim();
        if trimmed.is_empty() || trimmed.starts_with('#') {
            continue;
        }
        let fields: Vec<&str> = trimmed.split('\t').collect();
        if fields.len() < 3 {
            eprintln!("tasks: skipping line {} (expected id, algorithm, state)", number + 1);
            continue;
        }
        let task_id = fields[0]
            .parse::<u64>()
            .map_err(|_| std::io::Error::new(std::io::ErrorKind::InvalidData, "invalid task id"))?;
        tasks.push(Task {
            task_id,
            algorithm: fields[1].to_string(),
            max_depth: fields.get(3).and_then(|value| value.parse().ok()).unwrap_or(24),
            attempt: 0,
            state_hex: fields[2].to_string(),
        });
    }
    Ok(tasks)
}

fn load_completed(path: &Path) -> std::io::Result<Vec<TaskResult>> {
    if !path.exists() {
        return Ok(Vec::new());
    }
    let mut results = Vec::new();
    for line in BufReader::new(File::open(path)?).lines() {
        if let Ok(Message::Result(result)) = Message::decode(&line?) {
            results.push(result);
        }
    }
    Ok(results)
}

struct Shared {
    pending: VecDeque<Task>,
    in_flight: HashMap<u64, (Task, String, Instant)>,
    results: Vec<TaskResult>,
    writer: BufWriter<File>,
    max_attempts: u32,
    timeout: Duration,
}

impl Shared {
    fn take(&mut self, worker_id: &str) -> Option<Task> {
        let task = self.pending.pop_front()?;
        self.in_flight
            .insert(task.task_id, (task.clone(), worker_id.to_string(), Instant::now()));
        Some(task)
    }

    fn record(&mut self, result: TaskResult) {
        self.in_flight.remove(&result.task_id);
        let _ = writeln!(self.writer, "{}", Message::Result(result.clone()).encode());
        let _ = self.writer.flush();
        self.results.push(result);
    }

    /// Requeues work whose worker disappeared or stalled. Once `max_attempts` is
    /// exhausted the task is recorded as a failure instead of retried forever.
    fn reclaim_expired(&mut self) {
        let expired: Vec<u64> = self
            .in_flight
            .iter()
            .filter(|(_, (_, _, started))| started.elapsed() > self.timeout)
            .map(|(id, _)| *id)
            .collect();
        for task_id in expired {
            if let Some((task, worker, _)) = self.in_flight.remove(&task_id) {
                if task.attempt + 1 >= self.max_attempts {
                    self.record(TaskResult {
                        task_id,
                        worker_id: worker,
                        status: "timeout".to_string(),
                        length: -1,
                        verified: false,
                        seconds: self.timeout.as_secs_f64(),
                        moves: String::new(),
                    });
                    continue;
                }
                eprintln!("[coordinator] requeueing task {task_id} (attempt {})", task.attempt + 2);
                let retry = Task { attempt: task.attempt + 1, ..task };
                self.pending.push_back(retry);
            }
        }
    }

    fn finished(&self) -> bool { self.pending.is_empty() && self.in_flight.is_empty() }
}

fn run_local(tasks: Vec<Task>, workers: usize, runner: Runner, shared: Arc<Mutex<Shared>>) {
    let queue = Arc::new(Mutex::new(VecDeque::from(tasks)));
    let mut handles = Vec::new();
    for index in 0..workers.max(1) {
        let queue = Arc::clone(&queue);
        let runner = runner.clone();
        let shared = Arc::clone(&shared);
        handles.push(std::thread::spawn(move || {
            let worker_id = format!("local-{index}");
            loop {
                let task = queue.lock().unwrap().pop_front();
                let Some(task) = task else { break };
                let result = runner.run(&task, &worker_id);
                shared.lock().unwrap().record(result);
            }
        }));
    }
    for handle in handles {
        let _ = handle.join();
    }
}

fn serve(listener: TcpListener, shared: Arc<Mutex<Shared>>) -> std::io::Result<()> {
    listener.set_nonblocking(true)?;
    loop {
        {
            let mut guard = shared.lock().unwrap();
            guard.reclaim_expired();
            if guard.finished() {
                return Ok(());
            }
        }
        match listener.accept() {
            Ok((stream, address)) => {
                println!("[coordinator] worker connected from {address}");
                let shared = Arc::clone(&shared);
                std::thread::spawn(move || {
                    if let Err(error) = handle_worker(stream, shared) {
                        eprintln!("[coordinator] worker error: {error}");
                    }
                });
            }
            Err(error) if error.kind() == std::io::ErrorKind::WouldBlock => {
                std::thread::sleep(Duration::from_millis(25));
            }
            Err(error) => return Err(error),
        }
    }
}

fn handle_worker(stream: TcpStream, shared: Arc<Mutex<Shared>>) -> std::io::Result<()> {
    stream.set_read_timeout(Some(Duration::from_millis(250)))?;
    let mut writer = stream.try_clone()?;
    let mut reader = BufReader::new(stream);
    let mut worker_id = String::from("anonymous");

    loop {
        let assignment = shared.lock().unwrap().take(&worker_id);
        if let Some(task) = assignment {
            writeln!(writer, "{}", Message::Task(task).encode())?;
            writer.flush()?;
        } else if shared.lock().unwrap().finished() {
            let _ = writeln!(writer, "{}", Message::Bye.encode());
            return Ok(());
        }

        let mut line = String::new();
        match reader.read_line(&mut line) {
            Ok(0) => return Ok(()),
            Ok(_) => match Message::decode(&line) {
                Ok(Message::Hello { worker_id: id, .. }) => worker_id = id,
                Ok(Message::Result(result)) => {
                    println!("[coordinator] task {} -> {} ({} moves)", result.task_id, result.status, result.length);
                    shared.lock().unwrap().record(result);
                }
                Ok(Message::Heartbeat { .. }) => {}
                Ok(Message::Bye) => return Ok(()),
                Ok(Message::Error { message }) => {
                    return Err(std::io::Error::new(std::io::ErrorKind::Other, message));
                }
                Ok(other) => eprintln!("[coordinator] ignoring {other:?}"),
                Err(error) => return Err(std::io::Error::new(std::io::ErrorKind::InvalidData, error.0)),
            },
            Err(error)
                if error.kind() == std::io::ErrorKind::WouldBlock
                    || error.kind() == std::io::ErrorKind::TimedOut =>
            {
                continue;
            }
            Err(error) => return Err(error),
        }
    }
}

fn main() -> std::io::Result<()> {
    let args: Vec<String> = env::args().collect();
    let tasks_path = PathBuf::from(argument(&args, "--tasks", "tasks.tsv"));
    let results_path = PathBuf::from(argument(&args, "--results", "results.tsv"));
    let listen = argument(&args, "--listen", "127.0.0.1:7878");
    let local_workers = argument(&args, "--local", "0").parse::<usize>().unwrap_or(0);
    let timeout = argument(&args, "--timeout", "120").parse::<u64>().unwrap_or(120);
    let attempts = argument(&args, "--attempts", "3").parse::<u32>().unwrap_or(3);
    let abyss = argument(&args, "--abyss", "./abyss");

    let tasks = load_tasks(&tasks_path)?;
    let completed = load_completed(&results_path)?;
    let finished: HashSet<u64> = completed.iter().map(|result| result.task_id).collect();
    let remaining: Vec<Task> = tasks.iter().filter(|task| !finished.contains(&task.task_id)).cloned().collect();
    println!(
        "[coordinator] {} tasks, {} already complete, {} to run",
        tasks.len(),
        finished.len(),
        remaining.len()
    );

    let writer = BufWriter::new(OpenOptions::new().create(true).append(true).open(&results_path)?);
    let shared = Arc::new(Mutex::new(Shared {
        pending: VecDeque::from(remaining.clone()),
        in_flight: HashMap::new(),
        results: completed,
        writer,
        max_attempts: attempts,
        timeout: Duration::from_secs(timeout),
    }));

    if local_workers > 0 {
        run_local(remaining, local_workers, Runner::new(&abyss), Arc::clone(&shared));
    } else {
        let listener = TcpListener::bind(&listen)?;
        println!("[coordinator] listening on {listen}");
        serve(listener, Arc::clone(&shared))?;
    }

    let guard = shared.lock().unwrap();
    let verified = guard.results.iter().filter(|result| result.verified).count();
    println!(
        "[coordinator] {} results ({} verified) written to {}",
        guard.results.len(),
        verified,
        results_path.display()
    );
    Ok(())
}
