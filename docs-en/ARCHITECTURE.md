# System Architecture

This document explains the runtime architecture, data flow, and design rationale. For the packet format, see [protocol.md](protocol.md); for a file-by-file code guide, see [CODE_GUIDE.md](CODE_GUIDE.md); for terminology definitions, see [GLOSSARY.md](GLOSSARY.md).

## 1. System Overview

```mermaid
flowchart TB
  subgraph clients["Client process (multi-threaded)"]
    direction LR
    T1["client thread 1"]
    T2["client thread 2"]
    TN["client thread N"]
  end

  subgraph server["bank-server (multi-process)"]
    direction TB
    M["master process<br/>supervision, recovery, shutdown"]
    subgraph workers["worker process × N, each running an event loop"]
      direction LR
      W1["worker 1"]
      W2["worker 2"]
      WN["worker N"]
    end
    SHM[("POSIX shared memory<br/>ledger, idempotency, statistics<br/>robust mutex")]
  end

  subgraph disk["Data directory"]
    direction LR
    WAL[("wal.log")]
    SNAP[("snapshot.bin")]
  end

  clients <-->|"custom TCP protocol, one connection per thread"| workers
  M -.->|"fork, signal"| workers
  workers <-->|"transactions and queries"| SHM
  workers -->|"fdatasync per transaction, periodic snapshot"| disk
  M <-->|"recovery and snapshot on shutdown"| disk
```

| Course requirement | Corresponding design |
| --- | --- |
| Multi-threaded client with at least 100 concurrent connections | `bank-benchmark`: each client thread handles one connection |
| Multi-process server | Preforking Master-Worker |
| IPC | POSIX shared memory + process-shared robust mutex; signals for process control |
| Custom protocol | 16-byte header + body, see [protocol.md](protocol.md) |
| Shared library | `libbank_common.so`, shared by server and client |
| Security | CRC32, login authentication, XOR obfuscation |
| Reliability | heartbeats, automatic reconnect, graceful shutdown, timeout handling, crash recovery |

## 2. Modules and Dependencies

```mermaid
flowchart BT
  common["libs/common<br/>errors, bytes, CRC, logging, arguments"]
  protocol["libs/protocol<br/>framing and messages"]
  net["libs/net<br/>sockets and FrameStream"]
  ledger["libs/ledger<br/>ledger, WAL, snapshot, IPC"]
  client["libs/client<br/>BankClient"]
  server["apps/server"]
  cli["apps/client"]
  bench["apps/benchmark"]

  protocol --> common
  net --> protocol
  ledger --> common
  client --> net
  server --> ledger
  server --> net
  cli --> client
  bench --> client
```

Arrows point from user to dependency. `common`, `protocol`, and `net` are compiled into `libbank_common.so`; `ledger` knows nothing about the network, and `protocol` knows nothing about the ledger's internal structures, so the two sides can be developed and tested separately.

## 3. Division of Responsibilities Among Server Processes

### Master process

It does not handle any client requests and is only responsible for:

1. Locking the data directory, performing recovery, and creating shared memory and the listener.
2. Forking worker processes.
3. Waiting for signals with `sigwaitinfo`: `SIGCHLD` triggers recovery, and `SIGTERM`/`SIGINT` trigger graceful shutdown.

Fewer responsibilities mean less chance of errors; the master process is the only part not supervised by another process (it is supervised by the Docker restart policy).

### Worker process

Each worker process is a single-threaded event loop that uses `poll` to monitor the signalfd, the listener, and all connections simultaneously.

```mermaid
flowchart TD
  P["poll waits for events"] --> C["handle ready connections:<br/>write pending responses, read, process frame, write new response"]
  C --> T["check timeouts"]
  T --> A{"listener ready?"}
  A -->|yes| AC["accept one connection"]
  A -->|no| S{"SIGTERM received?"}
  AC --> S
  S -->|yes| D["stop accepting,<br/>respond to already received requests"]
  S -->|no| R["remove closed connections"]
  D --> R
  R --> E{"shutting down<br/>and no connections?"}
  E -->|no| P
  E -->|yes| X["exit with code 0"]
```

- All worker processes share the same listener and accept only one connection per iteration, letting connections spread naturally.
- All sockets in a worker process are nonblocking, so a slow client does not stall other connections.
- Waiting for the ledger mutex and `fdatasync` pauses the event loop. This is the cost of "persist every transaction and serialize globally"; see [Section 8](#8-performance-characteristics).

## 4. Shared Memory

```mermaid
flowchart TB
  subgraph region["SharedData (libs/ledger/shared_region.h)"]
    direction TB
    MU["pthread_mutex_t mutex<br/>PROCESS_SHARED + ROBUST"]
    subgraph locked["Protected by mutex"]
      direction TB
      POS["wal_bytes, records_since_snapshot"]
      ACC["accounts: balances + most recent 32 changes"]
      CLI["clients: most recent transaction per client"]
    end
    MET["metrics: lock-free atomic statistics"]
  end
  MU --- locked
  locked ~~~ MET
```

- Immediately `shm_unlink` after `shm_open`; worker processes inherit the mapping through fork. Even if all processes are killed with `kill -9`, the kernel reclaims the memory automatically, so nothing is left in `/dev/shm`.
- Space is actually allocated with `posix_fallocate`. Insufficient space is reported at startup rather than receiving `SIGBUS` midway through execution.
- The contents contain no pointers and no types that allocate memory, so all processes see the same meaning.

## 5. Transaction Flow

```mermaid
sequenceDiagram
  autonumber
  participant C as client thread
  participant W as worker process
  participant S as shared memory
  participant D as WAL
  C->>W: TRANSFER_REQ (request_id)
  W->>S: acquire mutex
  W->>S: query (client_id, request_id)
  alt retried request
    S-->>W: previous result
  else new request
    W->>S: validate accounts, amount, and balance
    W->>D: write record
    W->>D: fdatasync
    Note over W,D: from this point on, the transaction is guaranteed to take effect
    W->>S: debit, credit, record result
  end
  W->>S: release mutex
  W-->>C: TX_RSP (txid, balance)
```

### How ACID Is Achieved

| Property | Approach |
| --- | --- |
| Atomicity | A transaction has only one WAL record, and CRC32 determines whether it is complete; if complete, replay all of it; if incomplete, ignore all of it |
| Consistency | Validate before writing to WAL; after recovery, check that there are no negative balances and that the sum of balances matches expectations |
| Isolation | A global mutex executes transactions one at a time, which is equivalent to serializable |
| Durability | Reply to the client only after `fdatasync` succeeds |

### Idempotency

When a client times out, it cannot distinguish "the request never arrived" from "the response was lost", so it can only resend. For each `client_id`, the server remembers the most recent transaction:

| Received `request_id` | Handling |
| --- | --- |
| Greater than the recorded value | New request, execute it |
| Equal to the recorded value and identical content | Return the previous result without executing again |
| Equal to the recorded value but different content | `REQUEST_CONFLICT` |
| Less than the recorded value | `STALE_REQUEST` |

Remembering only the most recent transaction is sufficient because a single `BankClient` has only one request in flight at a time and `request_id` is monotonically increasing. The record is persisted together with the WAL and snapshot, so it remains valid after the server restarts.

The table has 1024 × 16 slots; only when it is full is the least recently transacted client in the same bucket evicted, so memory usage is fixed. In theory, an evicted client that resends an old request later would be treated as a new request; this requires a large influx of other clients into the same bucket during the retry window for it to happen.

## 6. Persistence and Crash Recovery

### Files

| File | Contents |
| --- | --- |
| `snapshot.bin` | Complete ledger state, ending with a CRC32 of the entire file |
| `wal.log` | Transactions after the snapshot, each a fixed 64 bytes |
| `lock` | Uses `flock` to ensure only one server uses this directory |

WAL record (big-endian):

| Offset | Length | Field |
| ---: | ---: | --- |
| 0 | 4 | magic `WAL1` |
| 4 | 8 | txid |
| 12 | 8 | timestamp (Unix milliseconds) |
| 20 | 8 | client_id |
| 28 | 8 | request_id |
| 36 | 8 | amount |
| 44 | 4 | account |
| 48 | 4 | counterparty |
| 52 | 1 | type |
| 53 | 1 | fund source |
| 54 | 6 | reserved, filled with 0 |
| 60 | 4 | CRC32 of the first 60 bytes |

A snapshot is first written to a temporary file and `fsync`ed, then the old file is replaced with `rename`, and only then is the WAL cleared. Interruption at any point leaves a complete snapshot on disk; if interrupted before the WAL is cleared, replay skips transactions already included according to txid.

### Recovery

Following [ADR-0001](adr/0001-fail-stop-recovery.md), fail-stop is used:

```mermaid
sequenceDiagram
  participant W1 as worker 1
  participant W2 as other workers
  participant M as master process
  participant D as snapshot + WAL
  participant C as client
  W1--xW1: dies mid-transaction
  W1-->>M: SIGCHLD
  C--xW1: connection drops
  opt worker waiting on mutex
    W2->>W2: receives EOWNERDEAD, exits immediately
  end
  M->>W2: SIGKILL
  M->>D: read snapshot, replay WAL
  M->>M: check invariants, create new shared memory
  M->>D: write new snapshot, clear WAL
  M->>W2: fork new worker processes
  C->>W2: reconnect, resend with same request_id
  W2-->>C: correct result (executed only once)
```

Outcome for each death point:

| Death point | WAL | After recovery | Client resend |
| --- | --- | --- | --- |
| Before writing WAL | no record | transaction does not exist | executed as a new request |
| Midway through writing WAL | incomplete record | record ignored | executed as a new request |
| After `fdatasync` | complete | takes effect after replay | returns previous result |
| Midway through applying to shared memory | complete | takes effect after replay | returns previous result |
| Before replying to client | complete | takes effect after replay | returns previous result |

All of the above have corresponding automated tests. The following conditions cause startup to be refused or service to stop rather than guessing at the correct data:

- WAL corruption in the middle (not the last record), or non-contiguous txid values.
- Snapshot corruption, or a WAL present without a snapshot.
- Recovery more than 5 times within 10 seconds; this is handled by the external supervisor.

## 7. Connection Management

```mermaid
stateDiagram-v2
  [*] --> WaitingForLogin: accept
  WaitingForLogin --> LoggedIn: valid LOGIN_REQ
  WaitingForLogin --> CloseAfterFlush: wrong PIN
  WaitingForLogin --> [*]: login timeout
  LoggedIn --> LoggedIn: handle request
  LoggedIn --> PauseReading: unsent response reaches 256 KiB
  PauseReading --> LoggedIn: client consumes response
  PauseReading --> [*]: write stalled
  LoggedIn --> [*]: idle or incomplete frame timeout
  LoggedIn --> CloseAfterFlush: malformed frame or graceful shutdown
  CloseAfterFlush --> [*]
```

| Mechanism | Problem it prevents |
| --- | --- |
| Login timeout | Connecting without logging in, occupying a connection |
| Incomplete frame timeout | Sending only half a frame and then stalling (slowloris) |
| Idle timeout + heartbeat | Connections left behind after a network interruption; normal idle connections are kept alive with heartbeats |
| Backpressure + write stalled | Sending only requests without reading responses, exhausting server memory |

### Graceful shutdown

1. The master process closes the listener and sends `SIGTERM` to all worker processes.
2. Worker processes respond to already received requests, finish flushing output, and exit.
3. If all exit normally, the master process writes the final snapshot. If `--shutdown-timeout-ms` is exceeded, it falls back to `SIGKILL` and skips the snapshot, replaying the WAL at the next startup.

Ctrl-C in a terminal sends `SIGINT` to the entire process group. Worker processes block `SIGINT`, so shutdown is always coordinated by the master process.

## 8. Performance Characteristics

| Operation | Bottleneck | Does adding worker processes help? |
| --- | --- | --- |
| Queries, heartbeats | CPU and network | Yes, until mutex contention or CPU saturation |
| Deposits, withdrawals, transfers | disk `fdatasync` latency | Almost none |

All transactions execute `fdatasync` inside the same mutex, so write throughput is approximately `1 / fdatasync latency`; queries also need the same mutex, so under mixed workloads they wait as well. This is the direct result of [SPEC](SPEC.md) choosing "`fdatasync` per transaction, global mutex". For measured data, see [BENCHMARK.md](BENCHMARK.md).

To increase write throughput, in order of benefit:

1. **Group commit**: multiple transactions share one `fdatasync`. Largest benefit, but requires changing the SPEC and ADR.
2. **Preallocated WAL**: avoids updating the file size on every append, reducing disk writes per transaction.
3. Use an SSD with power-loss protection (PLP).

## 9. Scope of Security

| Mechanism | Can do | Cannot do |
| --- | --- | --- |
| CRC32 | Detect corruption from transmission or storage | Prevent malicious tampering |
| XOR | Avoid packet contents appearing directly in plaintext | Prevent a motivated party from recovering them |
| PIN login | Can only operate one's own account | All accounts in the demo system share the same PIN |

This system is a course project, does not use TLS, and should not be exposed directly to the public internet.
