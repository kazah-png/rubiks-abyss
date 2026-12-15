# Security policy

## Supported versions

| Version | Supported |
|---|---|
| 0.1.x | yes |

## Reporting a vulnerability

Please do not open a public issue for a security problem. Report it privately to the
maintainers (GitHub security advisory on this repository is the preferred channel).
Include a description, the affected component, and a minimal reproduction.

You can expect an acknowledgement within a few days and a resolution plan within two
weeks for confirmed issues.

## Scope

This project is a computational research platform. The realistic attack surface is:

* **The cluster coordinator**: it listens on a TCP port and executes the `abyss` binary.
  Run it on a trusted network or loopback only; there is no authentication in the
  protocol (documented in [docs/distributed_computing/protocol.md](docs/distributed_computing/protocol.md)).
* **Experiment files**: SQLite databases and JSON experiment files are data, not code,
  but a maliciously crafted file could exhaust memory; run untrusted experiments in a
  sandbox.
* **State parsing**: the parser rejects malformed input rathe
