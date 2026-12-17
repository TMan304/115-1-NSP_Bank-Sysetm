# NSP_Bank-Sysetm

> [Chinese](README.md) | English

---

## Team Responsibilities

| Member | Module | Responsibilities |
| --- | --- | --- |
| Sajuna | A: Protocol and shared library | Packet format, CRC32, XOR, socket wrapper, logging; built as the shared `libbank_common.so` |
| TMan | B: Master process, recovery, and integration | Prefork, signal handling, graceful shutdown, WAL and snapshot, crash recovery, build system, and Docker |
| easn | C: Worker process and IPC | Event loop, connection timeouts, request handling, shared memory, robust mutex, transaction logic |
| Cyantus_LYX | D: Client and stress testing | Auto-reconnecting client, multi-threaded stress testing, latency and throughput statistics, dashboard and charts |

### Owned Files

| Module | Code | Tests | Report Sections |
| --- | --- | --- | --- |
| A | `libs/common/`, `libs/protocol/`, `libs/net/` | `common_test`, `frame_test`, `messages_test`, `protocol_test` | Protocol design: [protocol.md](docs-en/protocol.md), [ARCHITECTURE.md](docs-en/ARCHITECTURE.md) Section 9 |
| B | `main`, `master`, `server_config` under `apps/server/`<br/>`wal`, `snapshot`, `storage`, `file_util`, `failpoint` under `libs/ledger/`<br/>CMake, `docker/`, `scripts/demo.sh` | `storage_test`, `crash_recovery_test`, `lifecycle_test` | System architecture and recovery: [ARCHITECTURE.md](docs-en/ARCHITECTURE.md) Sections 1, 2, 3, 6 |
| C | `worker`, `connection`, `request_handler` under `apps/server/`<br/>`shared_region`, `ledger`, `transaction_engine` under `libs/ledger/` | `connection_test`, `request_handler_test`, `ledger_test`, `transaction_engine_test` | IPC and locking: [ARCHITECTURE.md](docs-en/ARCHITECTURE.md) Sections 4, 5, 7 |
| D | `libs/client/`, `apps/client/`, `apps/benchmark/`<br/>`benchmark.sh`, `dashboard.py`, `report.py`, `report_template.html` under `scripts/` | `stress_test`, `tests/support/` | Performance testing: [BENCHMARK.md](docs-en/BENCHMARK.md), [ARCHITECTURE.md](docs-en/ARCHITECTURE.md) Section 8 |

See [PRESENTATION.md](docs-en/PRESENTATION.md) for per-file responsibilities, the 8-minute speaking script (2 minutes per person), and oral exam questions.

See the "Screenshot Checklist" in [EVIDENCE.md](docs-en/EVIDENCE.md) for the screenshots each module must capture. The reviewers for Docker-related directories are listed in [CODEOWNERS](.github/CODEOWNERS).

---

## Overview

A multi-process banking service using a custom TCP protocol. It supports login, balance inquiry, deposit, withdrawal, transfer, and fund-source auditing. Transactions are ACID; `kill -9` at any step will not lose funds or cause duplicate deductions.

```mermaid
flowchart LR
  C["client<br/>multi-threaded"] <-->|custom TCP protocol| W["worker process × N<br/>event loop"]
  M["master process"] -.->|supervision and recovery| W
  W <--> S[("shared memory<br/>robust mutex")]
  W --> D[("WAL + snapshot")]
```

For the full architecture diagram and design rationale, see -> [docs-en/ARCHITECTURE.md](docs-en/ARCHITECTURE.md)

---

## Usage Guide

Requires Linux, GCC, CMake 3.25+, Ninja, and GoogleTest. Docker is also supported; see [docs-en/build.md](docs-en/build.md).

### Release Build

```bash
cmake --preset release && cmake --build --preset release
```

### Debug Build and Tests

```bash
cmake --preset debug && cmake --build --preset debug && ctest --preset debug
```

### Starting the Server

```bash
build/release/bin/bank-server
```

Listens on `127.0.0.1:9000` by default, creates 200 accounts (100000 each), and stores data in `data/`. Shut down gracefully with Ctrl-C.

### Starting the Client

Interactive mode:

```bash
build/release/bin/bank-client --account 1 shell
```

Single command:

```bash
build/release/bin/bank-client --account 1 transfer 2 500
```

### Stress Testing

```bash
build/release/bin/bank-benchmark --clients 100
```

### Reliability Demo

Demonstrates login, crash recovery, heartbeats, and graceful shutdown step by step:

```bash
scripts/demo.sh
```

Live dashboard that continuously `kill -9`s a worker process during a stress test (press `k` to trigger manually):

```bash
scripts/dashboard.py
```

![Throughput and slowest request while kill -9 runs during stress testing](docs-en/images/recovery.png)

For charts and data interpretation, see -> [docs-en/BENCHMARK.md](docs-en/BENCHMARK.md)

For all options, see -> [docs-en/CONFIGURATION.md](docs-en/CONFIGURATION.md)

---

## Documentation Index

Statuses are "Existing", "To Be Added", and "Read-Only".

### Specifications and Requirements

| Document | Status | Purpose |
| --- | --- | --- |
| [`docs-en/REQUIREMENTS.md`](docs-en/REQUIREMENTS.md) | Read-Only | Original course requirements |
| [`docs-en/SPEC.md`](docs-en/SPEC.md) | Existing | Actual project specification, scope, and acceptance criteria |
| [`docs-en/GLOSSARY.md`](docs-en/GLOSSARY.md) | Existing | Terminology and abbreviations: avoid ambiguity |
| [`docs-en/TEAM_GUIDE.md`](docs-en/TEAM_GUIDE.md) | Existing | Development guidelines |
| [`docs-en/protocol.md`](docs-en/protocol.md) | Existing | Communication protocol: packet definitions and server-client communication |
| [`docs-en/build.md`](docs-en/build.md) | Existing | Build environment: local and Docker builds, FAQ |
| [`docs-en/CONFIGURATION.md`](docs-en/CONFIGURATION.md) | Existing | Startup parameters, environment variable defaults, and valid values |

### Implemented Features

| Document | Status | Purpose |
| --- | --- | --- |
| [`docs-en/ARCHITECTURE.md`](docs-en/ARCHITECTURE.md) | Existing | Architecture diagrams, data flow, design rationale |
| [`docs-en/CODE_GUIDE.md`](docs-en/CODE_GUIDE.md) | Existing | Code guide and file descriptions |
| [`docs-en/PROJECT_STRUCTURE.md`](docs-en/PROJECT_STRUCTURE.md) | Existing | Directories and CMake targets |
| [`docs-en/PRESENTATION.md`](docs-en/PRESENTATION.md) | Existing | File-level responsibilities, speaking script, and oral exam preparation |
| [`docs-en/TESTING.md`](docs-en/TESTING.md) | Existing | Test methods mapped to acceptance criteria |
| [`docs-en/BENCHMARK.md`](docs-en/BENCHMARK.md) | Existing | Stress test methods, results, and interpretation |
| [`docs-en/EVIDENCE.md`](docs-en/EVIDENCE.md) | Existing | Runtime evidence for security and reliability |

### Decisions and Collaboration

| Document | Status | Purpose |
| --- | --- | --- |
| [`docs-en/adr/`](docs-en/adr/) | Existing | Key decisions and rationale |
| [`CODEOWNERS`](.github/CODEOWNERS) | Existing | Directory ownership |
| [`docs-en/agents/`](docs-en/agents/) | Existing | Primary reference documents for agents |
| [`AGENTS.md`](AGENTS.md) | Existing | Agent entry point |
