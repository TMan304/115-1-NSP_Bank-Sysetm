# Code Guide

For team members encountering this codebase for the first time. For the overall design and rationale, see [ARCHITECTURE.md](ARCHITECTURE.md); this guide explains "where the code is, how to read it, and why it is written this way."

## 1. Suggested reading order

1. [`libs/common/types.h`](../libs/common/types.h): basic types such as accounts, amounts, and transaction types.
2. [`libs/ledger/ledger.h`](../libs/ledger/ledger.h): ledger data structures and rules, pure logic and the easiest to read.
3. [`libs/ledger/transaction_engine.cc`](../libs/ledger/transaction_engine.cc): `Execute` is the core of the entire project, about 60 lines.
4. [`libs/protocol/messages.h`](../libs/protocol/messages.h): what the client and server exchange.
5. [`apps/server/worker.cc`](../apps/server/worker.cc) and [`master.cc`](../apps/server/master.cc): how the processes work.
6. [`libs/client/bank_client.cc`](../libs/client/bank_client.cc): `Call` explains how retries work.

## 2. Follow a transfer end to end

When running `bank-client transfer 2 700`:

| Step | Location | Description |
| ---: | --- | --- |
| 1 | `apps/client/commands.cc` `Transfer` | Parses arguments and calls `BankClient::Transfer` |
| 2 | `libs/client/bank_client.cc` `Call` | Allocates `request_id`; connects and logs in first if needed |
| 3 | `libs/client/bank_client.cc` `Exchange` | Encodes, sends, and waits for the response |
| 4 | `apps/server/worker.cc` `Worker::Run` | `poll` detects that the connection is readable |
| 5 | `apps/server/connection.cc` `ProcessFrames` | `FrameDecoder` assembles one complete frame |
| 6 | `apps/server/request_handler.cc` `Handle` | Decodes by opcode and creates a `Transaction` |
| 7 | `libs/ledger/transaction_engine.cc` `Execute` | Acquires the lock, deduplicates, validates, writes WAL, applies |
| 8 | `libs/ledger/ledger.cc` `ApplyTransaction` | Debits, credits, and records the result |
| 9 | `apps/server/connection.cc` `Flush` | Writes the response back to the socket |

The order of steps in `Execute` is the ACID guarantee and **must not be reordered**:

```cpp
const LedgerLock lock(data_);                        // acquire mutex
LookupRequest(...);                                  // 1. Resent requests immediately return the previous result
ValidateTransaction(...);                            // 2. Invalid transactions leave no trace
storage_->wal().Write(transaction, data_->wal_bytes); // 3. Write to WAL
storage_->wal().Sync();                              //    fdatasync: transaction takes effect from here on
ApplyTransaction(transaction, ledger);               // 4. Modify shared memory only at the end
```

## 3. Module notes

### `libs/common`: Basic utilities

| File | Purpose | Key points |
| --- | --- | --- |
| `error.h` | Error codes shared across the project | Values below 1000 are returned to the client and must not be changed |
| `result.h` | `Result<T>`: a value or an error | Marked `[[nodiscard]]`; forgetting to check an error fails compilation |
| `bytes.h` | Reads and writes field by field in big-endian | `ByteReader` does not go out of bounds when reading past the end; just check `Finished()` at the end |
| `crc32.h` | CRC32 | Can be computed incrementally |
| `log.h` | Logging | Does not use locks, so it cannot deadlock after fork |
| `option_parser.h` | Command line and environment variables | Shared by the three executables |
| `unique_fd.h` | RAII for file descriptors | No manual `close` needed |
| `types.h` | Business types | Amounts use integers, not floating point |

Standard pattern for `Result<T>`:

```cpp
Result<UniqueFd> fd = net::Connect(host, port, deadline);
if (!fd.ok()) return fd.error();   // failure: propagate the error upward
Use(std::move(fd).value());        // success: extract the value
```

### `libs/protocol`: Frame format

- `frame.h`: `EncodeFrame` produces a frame; `FrameDecoder` slices frames out of a byte stream. TCP does not preserve message boundaries, so data is first accumulated with `Append`, then extracted by calling `Next` repeatedly.
- `messages.h`: one struct per message type; the field order of `Write` and `Read` must match. `EncodeMessage` and `DecodeMessage` are templates, so adding a message does not require modifying them.

### `libs/net`: Socket wrappers

- `socket.h`: creates connections and performs single reads/writes. `IoState` organizes the return values of `recv`/`send` and `errno` into four cases; callers handle them with `switch`.
- `frame_stream.h`: send/receive that waits until completion or timeout, used by the client. The server must not use it because waiting blocks the event loop.

### `libs/ledger`: Ledger and persistence

```mermaid
flowchart TD
  E["TransactionEngine<br/>sole entry point for executing transactions"] --> L["ledger<br/>pure logic: validation, apply, deduplication"]
  E --> R["SharedRegion, LedgerLock<br/>shared memory and mutex"]
  E --> S["Storage<br/>recovery and checkpoint"]
  S --> W["Wal"]
  S --> N["snapshot"]
  S --> L
```

| File | Key points |
| --- | --- |
| `ledger.h` | Performs no I/O. Normal execution and recovery replay share `ApplyTransaction`, so their results are necessarily identical |
| `shared_region.h` | When `LedgerLock` detects that the previous owner died, it directly `FailStop`s without attempting repair |
| `wal.h` | `ReadAll` only tolerates the last record being incomplete; all other corruption is treated as an error |
| `snapshot.h` | Writes a temporary file, `fsync`, `rename`, ensuring no half-written snapshot can appear |
| `storage.h` | Combines the above components; `Recover` is the path shared by startup and crash recovery |
| `failpoint.h` | For tests only; `kill -9` itself at specified steps |

### `libs/client`: `BankClient`

`Call` divides errors into two categories to decide whether to retry:

- **Server explicitly answered** (insufficient balance, wrong PIN, etc.): return directly.
- **Unknown outcome** (disconnect, timeout): discard the connection, wait, reconnect, and resend with the **same** `request_id`.

The wait time starts at 50 ms and doubles up to 2 seconds, with a random reduction of 0 to 50% to avoid many clients reconnecting at the same time.

### `apps/server`

| File | Key points |
| --- | --- |
| `server_config.cc` | Parses and validates configuration |
| `master.cc` | `Run` is the signal loop; `RecoverFromCrash` and `Shutdown` are the two main flows |
| `worker.cc` | `Run` is the event loop |
| `connection.cc` | Per-connection buffers, timeouts, and backpressure |
| `request_handler.cc` | Frame in, frame out; does not touch sockets, making it easy to test |

### `apps/client` and `apps/benchmark`

- `commands.cc`: single-shot commands and interactive mode share `RunCommand`. Interactive mode waits for input with `poll` and sends a heartbeat when idle.
- `load_generator.cc`: each `LoadThread` owns its own `BankClient` and statistics, so threads do not interfere during execution; `StartGate` makes all connections finish establishing before starting simultaneously.
- `report.cc`: computes p50/p95/p99 and outputs tables and JSON.
- `timeline.cc`: while a stress test is running, writes each thread's progress as one CSV line at fixed intervals. Each thread updates its own `LiveProgress` with relaxed atomics and exclusively occupies a cache line, so threads do not wait on each other.

### `scripts`

- `dashboard.py`: starts the server and stress test, reads time-series data through a pipe, and obtains process status from `/proc` and server logs; responsible for `kill -9` on the worker process and updating the terminal screen.
- `report.py`: organizes the data and fills in `report_template.html`.
- `report_template.html`: draws charts with JavaScript, without external resources.

## 4. Common misunderstandings

**Why not handle `EOWNERDEAD` and keep serving?** When the process holding the lock dies, it may have debited without yet crediting. Repairing in place requires determining which step it stopped at; rebuilding from the WAL has only one path and is easy to verify. See [ADR-0001](adr/0001-fail-stop-recovery.md).

**Why terminate the process when `fdatasync` fails, but `write` failure can return an error?** A `write` failure means the record is definitely incomplete and the next record will overwrite it. When `fdatasync` fails, it is impossible to know whether the data reached disk, so replying success or failure could both be wrong.

**Why does the worker process use `_exit` instead of `exit`?** The child process copied the entire memory space from the master process; `exit` would perform cleanup work that is not its responsibility.

**Why are rejected transactions not recorded with `request_id`?** They did not change any state; they can simply be evaluated again on resend.

**Why can the transaction count printed at shutdown be lower than txid?** The statistics counter increments after the transaction is applied; if the process dies before that, the transaction is not counted. Statistics are for reference only; the ledger is authoritative by txid.

## 5. Code style

- Primarily Google C++ Style, configured in [`.clang-format`](../.clang-format):

  ```bash
  git ls-files '*.cc' '*.h' | xargs clang-format -i
  ```

- Comments explain "why" and usage restrictions, without repeating what the code already expresses.
- Header comments are written for users; `.cc` comments are written for maintainers.
- I/O and transaction functions return `Result` and do not throw exceptions.
- Warnings are treated as errors (`-Werror`).
