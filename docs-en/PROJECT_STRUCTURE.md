# Project Structure

This document explains what goes in each directory. For runtime behavior see [ARCHITECTURE.md](ARCHITECTURE.md), for descriptions of each file see [CODE_GUIDE.md](CODE_GUIDE.md), and for the documentation list see the "Documentation Index" in [`README.en.md`](../README.en.md).

## Directory Tree

| Directory | Purpose |
| --- | --- |
| `libs/common/` | Error handling, serialization, CRC32, logging, argument parsing |
| `libs/protocol/` | Frames and messages for the custom protocol |
| `libs/net/` | TCP socket wrapper |
| `libs/ledger/` | Ledger, WAL, snapshot, shared memory |
| `libs/client/` | `BankClient` with automatic reconnection and resending |
| `apps/server/` | `bank-server` |
| `apps/client/` | `bank-client` |
| `apps/benchmark/` | `bank-benchmark` |
| `tests/unit/` | Tests that do not start a server |
| `tests/integration/` | Tests that start a real server, including stress tests |
| `tests/support/` | Helper utilities shared by tests |
| `cmake/` | Shared CMake configuration |
| `docker/` | Containers and deployment |
| `scripts/` | Stress testing, demo, live dashboard, and chart scripts |
| `docs/`, `docs-en/` | Documentation (Chinese original, English translation) |

## CMake Targets

| Target | Kind | Contents |
| --- | --- | --- |
| `bank_common` | Shared library (`.so`) | `common`, `protocol`, `net`, shared by server and client |
| `bank_ledger` | Static library (`.a`) | `ledger`, used only by the server |
| `bank_client` | Static library (`.a`) | `client` |
| `bank_server_core` | Static library (`.a`) | `apps/server` except `main.cc`, linked by tests |
| `bank-server`, `bank-client`, `bank-benchmark` | Executables | |
| `unit_tests`, `integration_tests` | Executables | |

Include paths are rooted at `libs/`, e.g. `#include "ledger/wal.h"`.
