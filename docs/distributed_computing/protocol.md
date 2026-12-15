# Cluster protocol (abyss-cluster/1)

The coordinator and the workers exchange UTF-8 lines over TCP. One message per line,
fields separated by tabs. The format is deliberately boring so it can be inspected with
`telnet` and reimplemented in any language.

## Messages

| Direction | Message | Fields |
|---|---|---|
| worker -> coordinator | `HELLO` | `worker_id`, `capacity` |
| coordinator -> worker | `TASK` | `task_id`, `algorithm`, `max_depth`, `attempt`, `state_hex` |
| worker -> coordinator | `RESULT` | `task_id`, `worker_id`, `status`, `length`, `verified`, `seconds`, `moves` |
| worker -> coordinator | `HEARTBEAT` | `worker_id` |
| coordinator -> worker | `BYE` | - |
| either | `ERROR` | `message` |

```
HELLO	w1	1
TASK	17	kociemba	24	0	cx1:030005...
RESULT	17	w1	solved	20	true	4.512345	U' F B R' L ...
BYE
```

`moves` is the last field and may contain spaces. Unknown message kinds and malformed
fields are rejected instead of guessed at, so a protocol mismatch cannot be silently
misread.

## Scheduling

* The coordinator keeps a pending queue, removes a task when it hands it out, and tracks
  `(task, worker, start_time)` while it is in flight.
* A worker that disconnects or exceeds `--timeout` seconds causes the task to be
  requeued with `attempt + 1`, up to `--attempts`. Beyond that the task is recorded with
  status `timeout`.
* There is no locking or shared state on disk beyond the results file: the coordinator
  is the single writer.

## Checkpointing and resumption

Every result is appended to the results file (`RESULT ...` lines) and flushed
immediately. On startup the coordinator reads that file, extracts the completed task
ids, and skips them. A crashed campaign can therefore be resumed by rerunning the same
command with the same files.

## Local mode

`--local N` runs N in-process worker threads, each executing its own `abyss` process.
This is the recommended first step and the mode covered by `cluster/tests` and by the
end-to-end run in the README.

## Task files

```
# id<TAB>algorithm<TAB>state_hex<TAB>max_depth
0	kociemba	cx1:0300...	24
```

`cluster/tasks.example.tsv` is generated from uniformly random states so that the
examples are reproducible.

## Failure semantics

| Situation | Behaviour |
|---|---|
| worker process dies | task requeued, attempt incremented |
| solver returns no solution | recorded with `verified=false`, not retried |
| CLI not found | result carries `spawn_error:...` |
| coordinator restarts | completed tasks are skipped, in-flight ones run again |

## Security

The protocol has no authentication: it is designed for a trusted network or a
loopback-only experiment. Do not expose the coordinator to an untrusted network without
adding transport security - a documented non-goal for version 0.1.
