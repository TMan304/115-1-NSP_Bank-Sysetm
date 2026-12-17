# Bank System — Project Specification

> Status: Implemented in C++17 according to this specification; see `docs-en/adr/0002-cpp17.md` for the language choice.

This document is the actual specification for this project; the original course requirements are in `docs-en/REQUIREMENTS.md`. Term definitions are in `docs-en/GLOSSARY.md`, and directory and module boundaries are in `docs-en/PROJECT_STRUCTURE.md`.

## Project Positioning

NSP Bank System is a client-server banking service, focusing on:

- The client uses multiple threads, supports 100 concurrent connections, and measures latency and throughput.
- The server uses multiple processes: one master process manages multiple server processes; each server process runs an event loop and handles multiple connections.
- A custom application-layer protocol, not using HTTP/WebSocket.
- Shared state is stored in POSIX shared memory, using a process-shared robust mutex.
- Full ACID: WAL + snapshot + per-transaction `fdatasync`; crashes use fail-stop recovery.

## Language and Environment

- Languages: C++17/POSIX/GCC.
- Development environment: Ubuntu 24.04.
- CMake project: `bank_system`; namespace: `bank::*`.
- Executables: `bank-server`, `bank-client`, `bank-benchmark`.
- Build: CMake presets; multi-stage Docker.
- Dependencies: standard library + GTest.
- No undefined abbreviations.

## Service Scope

- Login handshake
- Balance query
- Deposit
- Withdrawal
- Transfer
- Audit funding sources: query the account's most recent 32 transactions, including the funding source (cash, salary, interbank transfer, intra-bank transfer) and the counterparty account for transfers
- Heartbeat/keep-alive
- Connection/request timeouts
- Graceful shutdown (SIGINT, SIGTERM)
- Error responses

## Server and Client Architecture

### Server

1. Master process

   - Create the listening socket, shared memory, WAL/snapshot.
   - Run recovery at startup.
   - Fork multiple worker processes; supervise, restart, and handle SIGTERM/SIGINT.
   - On SIGTERM/SIGINT, stop accepting new connections and notify worker processes to finish in-flight requests; force termination on timeout, then release shared memory and WAL.

2. Worker process

   - One event loop per process (`poll`).
   - Nonblocking sockets, partial frame buffers, timeout, backpressure.
   - Accept connections, decode requests, execute transactions, and write back responses.
   - Do not create threads inside a worker process; forking must happen before any thread is created.

### Client

- Multi-threaded; each thread is responsible for one connection, rather than a single thread managing multiple connections.
- Collect statistics on latency p50/p95/p99, throughput, and error rate.
- After detecting a disconnection, reconnect with progressively increasing intervals; unacknowledged requests may be resent, and the server deduplicates using `(client_id, request_id)`.

## ACID and Reliability

- Isolation: global process-shared robust mutex, serialized transactions, providing serializable isolation.
- Atomicity: the WAL record is written first and `fdatasync`'d, and is applied to shared memory only after it succeeds.
- Consistency: before a transaction, check that the account exists, the amount is valid, the balance is non-negative, and the total transfer amount is conserved.
- Durability: WAL and snapshot are placed on a persistent volume; `fdatasync` completes before ACK.
- Idempotency: the client provides `(client_id, request_id)`; the server retains processed results so retries do not debit twice.
- Crash recovery: fail-stop. If any server process dies during a transaction, the master stops all server processes, rebuilds shared state from snapshot + WAL, and then restarts them. See `docs-en/adr/0001-fail-stop-recovery.md` for the decision record.

## Configuration

- Only CLI + environment variables are supported.
- Client host defaults to `127.0.0.1`, connecting to the local server
- Client port defaults to 9000
- Server bind defaults to `127.0.0.1`
- Server port defaults to 9000
- All configuration, defaults, and ranges are documented in `docs-en/CONFIGURATION.md`.

## Acceptance Criteria

- CMake Debug/Release/ASan+UBSan/TSan all configure/build.
- All GTest unit, integration, and stress tests pass.
- 100 concurrent clients complete the test, outputting latency and throughput.
- Transactions maintain invariants under concurrency.
- `kill -9` before WAL write, after `fdatasync`, during apply to shared memory, and before ACK: after restart, data is correct and retries do not debit twice.
- Docker compose can start server + client; WAL/snapshot use a persistent volume.
- SIGINT/SIGTERM can perform graceful shutdown: no zombie processes, shared memory and WAL closed normally.
