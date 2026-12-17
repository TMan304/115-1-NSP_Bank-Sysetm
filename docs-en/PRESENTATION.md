# Presentation Roles and Oral Exam Preparation

The whole session is 8 minutes, 2 minutes per person for four people. Each person's assigned files, speaker script, and possible questions are in their own section; the [common questions](#common-questions-everyone-must-know) must be known by everyone.

Term definitions are in [GLOSSARY.md](GLOSSARY.md), and the file-by-file guide is in [CODE_GUIDE.md](CODE_GUIDE.md). Below, locations are identified by function name rather than line number, because line numbers change with edits.

## Timeline

| Time | Speaker | Slides | Topic |
| --- | --- | --- | --- |
| 0:00 – 2:00 | A Sajuna | 1 – 4 | Project goals, protocol design |
| 2:00 – 4:00 | B TMan | 5 – 6 | System architecture, crash recovery |
| 4:00 – 6:00 | C easn | 7 – 8 | Worker and IPC, ACID transactions |
| 6:00 – 8:00 | D Cyantus_LYX | 9 – 12 | Client, test results, Demo, summary |

The scripts are in English and match the speaker notes on each slide of the four-person deck (Bank-System (8 min, 4 presenters)). Each is 237 to 255 English words, which at 130 words per minute is 109 to 118 seconds, leaving time for handoffs. Please practice and time yourselves individually; when changing a script, update both places.

## Presentation Rules and Submission Checklist

Each group has 8 minutes, entirely in English. The instructor will call on people according to the roles on the slides and will ask only about their own part.

- [ ] Fill in the project topic in class on the day
- [ ] Submit the final presentation file
- [ ] Submit the GitHub project, and confirm that `main` is the final version
- [x] List all team member names on the title slide (Slide 1)
- [x] List each person's role on the slides (Slide 2)
- [ ] Record the Demo video and put it on Slide 11
- [x] Add screenshots according to the screenshot list in [EVIDENCE.md](EVIDENCE.md)
- [ ] Rehearse with all four people and a timer, including handoffs and video playback

### Recording the Demo Video

D is responsible for this. Using the dashboard, a single screen shows 100 connections, `kill -9`, recovery time, and the final balance check:

```bash
scripts/dashboard.py --seconds 25 --kill-every 5
```

1. Set the terminal to at least 110 × 40, enlarge the font, and record in 16:9.
2. Record until `PASSED` appears at the end, then trim to about 25 seconds; no audio is needed.
3. Put it on Slide 11, and play it while reading that slide's script during the presentation.
4. Test playback once on the presentation computer, and save a separate copy of the video file in case the slides cannot play it.

The number of requests varies between runs, so the numbers in the video will not equal 13,652,429 in the slides; the latter comes from the 30-second test recorded in [BENCHMARK.md](BENCHMARK.md).

## How to Prepare

1. Read your own files in the order shown in the table, from top to bottom.
2. Answer your own questions without looking at the answers; if you cannot answer, go back to the corresponding function.
3. Be able to **open immediately** the function corresponding to a question in an editor, and explain it line by line.
4. Complete at least one "Hands-on Verification": change one line, predict which test will fail, then run it to verify.
5. Quiz each other in pairs: A with C, B with D, then swap.

All results in parentheses under "Hands-on Verification" have actually been run. Remember to revert after editing: `git checkout -- file`.

How to run a specific test:

```bash
cmake --build --preset debug && ctest --preset debug -R FrameTest
```

If you do not know an answer, say "That part is handled by so-and-so; what I know is..." Do not guess.

---

## A: Protocol and Shared Library (Sajuna)

In one sentence: **Turn TCP's byte stream into reliable, verifiable messages.**

### Assigned Files

About 1,550 lines under `libs/`, built into `libbank_common.so`. The recommended reading order is as follows:

| File | Lines | Contents | Must be able to explain |
| --- | ---: | --- | --- |
| `common/bytes.h` | 100 | `ByteWriter`, `ByteReader` | Why shift byte by byte instead of directly `memcpy`-ing a struct |
| `common/crc32.h`, `.cc` | 52 | CRC32 | `BuildTable` builds the table at compile time; the `previous` parameter allows incremental computation |
| `protocol/frame.h`, `.cc` | 165 | Header, XOR, frame splitting | Check order in `EncodeFrame` and `FrameDecoder::Next` |
| `protocol/messages.h`, `.cc` | 348 | Bodies of 13 opcodes | The two templates `EncodeMessage` and `DecodeMessage` |
| `net/socket.h`, `.cc` | 224 | Listen, connect, accept, single read/write | `ConnectTo`, `FromReturnValue`, `WaitFor` |
| `net/frame_stream.h`, `.cc` | 85 | Waiting send/receive, for client use only | Why the server must not use it |
| `common/result.h`, `error.h`, `.cc` | 141 | `Result<T>` and error codes | Error codes 1000 and above are not sent over the network |
| `common/log.h`, `.cc` | 119 | Logging | Each line calls `write` only once |
| `common/types.h`, `.cc` | 118 | Amounts, transaction types, funding source | Why amounts use integers |
| `common/option_parser.h`, `.cc` | 154 | Command line and environment variables | Command line takes precedence over environment variables |
| `common/unique_fd.h` | 45 | RAII for file descriptors | Why it can be moved but not copied |

Tests: `common_test.cc`, `frame_test.cc`, `messages_test.cc` in `tests/unit/`, and `tests/integration/protocol_test.cc`.

Documentation: [protocol.md](protocol.md), [ARCHITECTURE.md](ARCHITECTURE.md) Section 9.

### Script (Slides 1 – 4, about 255 words)

**Slide 1: Cover**

> Good afternoon, everyone. Our project is Bank-System, a high-concurrency banking service written in C++17 on raw TCP sockets.

**Slide 2: Roles**

> We split the work by module. I am Sajuna, and I am responsible for the protocol and the shared library. TMan is responsible for the Master process and recovery. easn is responsible for the Worker processes and transactions. Cyantus is responsible for the client and stress testing.

**Slide 3: Goals**

> Our goals are simple to say but hard to achieve. Hundreds of users may deposit, withdraw, and transfer at the same time, and the balances must always be correct. If a process crashes at any moment, no money may be lost, and nobody may be charged twice.

**Slide 4: Protocol**

> Let me start with the protocol. TCP is a byte stream. One read may return half a message, or several messages together. So every message starts with a 16-byte header. It contains a magic number, the total length, an operation code, flags, and a CRC32 checksum.
>
> The receiver checks the magic number and the length as soon as the header arrives, so a fake length cannot waste our memory. When the whole message is here, it checks the CRC. In our tests we flip every single bit of a message, and every flip is detected.
>
> We also obfuscate the body with XOR. This is not encryption. A real bank should use TLS.
>
> All of this is compiled into one shared library. The server and the client use the same code, so they always agree on the format. Next, TMan will explain the server.

### Possible Questions

**Why do we need the length in the header? Isn't one `recv` one packet?**
No. TCP is a byte stream; there is no correspondence between the number of `recv` calls and the number of `send` calls by the peer. `FrameDecoder` accumulates data with `Append`, and `Next` splits frames according to the length. `FrameTest.ReassemblesByteByByte` and `SplitsCoalescedFrames` test the fragmented and coalesced cases respectively.

**In what order does `FrameDecoder::Next` check things? Why?**
Magic, length, flags, then wait for the complete body and check the CRC. The first three only need the header and can be rejected early; the CRC requires the complete body. The length limit is 16 + 65,536 bytes, so the peer cannot exhaust memory with an enormous length.

**What does the CRC cover? Is obfuscation done before or after CRC calculation?**
The first 12 bytes of the header plus the **body actually transmitted**, meaning XOR first and then CRC. The receiver therefore verifies the CRC first and only restores the body after it passes, so it never processes corrupted data. The header is also covered, so changes to the opcode or length are detected as well.

**Can CRC32 prevent someone from tampering with packets?**
No. CRC has no key, so an attacker can modify the content and recompute it. It can only detect transmission errors. Preventing tampering requires HMAC or TLS.

**TCP already has a checksum, so why do we also need CRC32?**
TCP's checksum is only 16 bits, is relatively weak, and protects only the transmission path. CRC32 verifies the data again at the application layer and can also catch cases where the program itself builds a packet incorrectly.

**Is XOR secure? Why not use AES directly?**
It is not secure. The key is only 1 byte, so at most 255 tries will recover it. We use it only to keep plaintext from appearing directly in packets, and the documentation also states that it is not encryption. Real confidentiality should use TLS, which is listed as out of scope in [SPEC.md](SPEC.md). `ApplyXor` adds a position-dependent pad, so consecutive identical bytes are not identical after obfuscation.

**Why use big-endian? Will different CPUs cause problems?**
Big-endian is the network convention. `ByteWriter` and `ByteReader` process data byte by byte with shifts, so the result is independent of the CPU's byte order and unaffected by struct padding; therefore `htonl` is not needed.

**What happens if the body sent by the peer is too short?**
When `ByteReader` reads out of bounds, it returns 0 and sets `ok()` to `false`, without accessing invalid memory. `DecodeMessage` checks once at the end with `Finished()`, and returns `kMalformedBody` for a body that is too short or has leftover data.

**Why does `ConnectTo` still check `SO_ERROR` after `poll`?**
A nonblocking `connect` first returns `EINPROGRESS`. The socket becoming writable only means "there is a result"; it also becomes writable on failure, so `SO_ERROR` is needed to get the actual result.

**What do `MSG_NOSIGNAL`, `TCP_NODELAY`, and `SO_REUSEADDR` each do?**
When the peer has already closed the connection, `send` returns an error instead of raising `SIGPIPE` and terminating the process; disables the Nagle algorithm so small packets are not delayed; allows the server to restart without waiting for `TIME_WAIT` to end.

**What is the difference between `EAGAIN` and `recv` returning 0?**
`EAGAIN` means there is currently no data and the connection is still healthy; returning 0 means the peer has closed. `FromReturnValue` converts them to `kWouldBlock` and `kClosed` respectively.

**Why use `Result<T>` instead of exceptions?**
Network and disk errors are part of the normal flow, so putting them in the return type makes them visible to the caller. With `[[nodiscard]]` and `-Werror`, forgetting to handle a return value fails compilation.

**If multiple processes write logs at the same time, will the contents interleave?**
Not when output goes to a pipe. Each line is assembled on the stack, at most 1,024 bytes, which is smaller than Linux's `PIPE_BUF` (4,096), and then sent with one `write`; the kernel guarantees no interleaving. Also, because no lock is used, there is no deadlock after fork.

### Hands-on Verification

- Change `kCrcCoveredHeaderBytes` to 8 and predict which test will fail. (`DetectsEverySingleBitFlip`: the opcode and flags are no longer protected.)
- Remove the length check in `Next`, then run `FrameTest`. (`RejectsOversizedLengthFromHeaderAlone` fails, and `DetectsEverySingleBitFlip` segfaults directly: when the length is smaller than the header, the subtraction underflows.)

---

## B: Master Process, Recovery, and Integration (TMan)

In one sentence: **Manage the lifecycle of all processes and restore data to the correct state after a crash.**

### Assigned Files

The program is about 1,140 lines, plus about 550 lines of build and deployment configuration.

| File | Lines | Contents | Must be able to explain |
| --- | ---: | --- | --- |
| `apps/server/main.cc` | 21 | Program entry point | Parse configuration, then hand off to `Master::Run` |
| `apps/server/master.h`, `.cc` | 304 | Prefork, signals, recovery, shutdown | Step order in `Start`, `RecoverFromCrash`, `Shutdown` |
| `apps/server/server_config.h`, `.cc` | 150 | All parameters and valid ranges | Default of 4 workers, idle timeout of 30 seconds |
| `libs/ledger/wal.h`, `.cc` | 167 | 64-byte transaction journal records | How `ReadAll` detects a torn tail, `Sync` |
| `libs/ledger/snapshot.h`, `.cc` | 192 | Full ledger state file | The four steps of `SaveSnapshot` |
| `libs/ledger/storage.h`, `.cc` | 161 | Combines WAL and snapshot | `Recover`, `Replay`, `Checkpoint` |
| `libs/ledger/file_util.h`, `.cc` | 76 | Full file read/write, directory sync | Why `WriteFully` needs a loop |
| `libs/ledger/failpoint.h`, `.cc` | 64 | Testing: `kill -9` itself at a specified step | The four points in time |
| `CMakeLists.txt` (root, `libs/`, `apps/`, `tests/`), `CMakePresets.json`, `cmake/CompilerOptions.cmake` | 253 | Build system | Which is `.so`, which is `.a`, `$ORIGIN` |
| `docker/Dockerfile`, `Dockerfile.dockerignore`, `compose.yaml`, `.devcontainer/` | 241 | Containers | Multi-stage; no image is produced if tests fail |
| `scripts/demo.sh` | 60 | Reliability demonstration | Can run live |

Tests: `tests/unit/storage_test.cc`, and `crash_recovery_test.cc` and `lifecycle_test.cc` in `tests/integration/`.

Documentation: [ARCHITECTURE.md](ARCHITECTURE.md) Sections 1, 2, 3, and 6, [ADR-0001](adr/0001-fail-stop-recovery.md), [build.md](build.md), [CONFIGURATION.md](CONFIGURATION.md).

### Script (Slides 5 – 6, about 235 words)

**Slide 5: Architecture**

> Thank you. I am responsible for the Master process, recovery, and integration.
>
> The server has one Master process and four Worker processes by default. The Master prepares everything first. It locks the data directory, creates the shared memory, recovers the ledger into it, and opens the listening socket. Only then does it fork the Workers, so they all inherit the same resources.
>
> The Master never handles a transaction. It only supervises, because a simple process is less likely to fail. We also do not use signal handlers for control. Signals are blocked before the fork, and the main loop takes them one by one.

**Slide 6: Crash Recovery**

> Now, recovery. Every transaction is written to the write-ahead log and synced to disk before the ledger changes. After every one hundred thousand transactions, we save a full snapshot and clear the log.
>
> If a Worker dies, the shared memory may be half updated. We do not try to repair it. The Master stops all Workers, loads the snapshot, replays the log, and starts new Workers. In our test this took only 7 to 17 milliseconds. The listening socket stays open, so new clients wait instead of being refused.
>
> We tested this by killing a Worker at four points: before the log write, after the sync, between the debit and the credit, and before the reply. In all four cases, the transfer happened exactly once. Next, easn will explain how a Worker handles a transaction.

### Possible Questions

**What is prefork? Why not fork once per connection?**
At startup, a fixed number of workers is forked in advance, and each worker handles many connections. Forking once per connection incurs process creation cost, and a thousand connections would mean a thousand processes.

**Can the steps in `Start` be reordered?**
No. Signals must be blocked before the fork so workers inherit the mask and `SIGCHLD` is not missed. Shared memory and the listener must be created before the fork so workers inherit the same ones. Recovery must finish before listening so clients do not connect to a server that is not ready yet.

**When the user presses Ctrl-C, which processes receive `SIGINT`?**
All processes in the foreground process group receive it. Workers inherited the blocked mask, so they are unaffected; the master retrieves it with `sigwaitinfo`, enters `Shutdown`, and sends `SIGTERM` to each worker.

**Why call `waitpid`? Why use a loop?**
Without reaping, terminated children become zombie processes. Multiple `SIGCHLD` signals may coalesce into one, so `ReapWorkers` uses `WNOHANG` to keep reaping until there are none left.

**Only one worker died, so why restart all of them?**
It may have died midway through a transaction, leaving shared memory only half updated. Rebuilding everything uniformly leaves only one recovery path, which is easy to verify. The cost is a brief interruption. The decision is recorded in [ADR-0001](adr/0001-fail-stop-recovery.md), which also documents the alternatives not adopted.

**Won't terminating the other workers with `SIGKILL` lose transactions?**
No. Transactions that have already been replied to are in the WAL; for a transaction in progress, a complete WAL record is replayed and an incomplete one is ignored, and the client resends it.

**What happens if the last WAL record is only half written?**
Each record is a fixed 64 bytes, and the last 4 bytes are a CRC32. When `ReadAll` finds the last record incomplete, it ignores it, because it has not finished syncing and therefore was never replied to the client. If corruption is in the middle, it means this was not a simple interruption, so startup is refused.

**What if the last record was already replied to, and then corrupted by a disk failure?**
Currently it cannot be distinguished and will be ignored as a torn tail, so that transaction is lost. This is a known limitation: the WAL protects against crashes, not storage media damage. Protecting against the latter requires replication or RAID.

**Why `fdatasync` instead of `fsync`? Isn't calling `write` enough?**
`write` only writes to the page cache, so data is lost on power failure. `fdatasync` writes data and the metadata needed to read it (such as file length) to disk, while omitting information such as modification time, making it cheaper.

**Why does `SaveSnapshot` not overwrite the old file directly?**
A crash halfway through writing would leave neither the old nor the new file intact. So it writes a temporary file, calls `fsync`, then `rename`, and finally syncs the directory. `rename` is atomic, so a complete snapshot exists on disk at every point in time. Syncing the directory makes the rename itself reach disk as well.

**If the snapshot is written but the WAL is not yet cleared when the system crashes, will transactions execute twice?**
No. `Replay` skips transactions whose txid is less than or equal to `last_txid`. The test is `SkipsTransactionsAlreadyInSnapshot`.

**What if the Master itself dies?**
Workers set `PR_SET_PDEATHSIG`, so the kernel terminates them as well. Afterward, Docker's restart policy restarts the service and the recovery flow runs again.

**If a Worker crashes immediately on startup, will it restart forever?**
No. If there are more than 5 crashes within 10 seconds, it gives up and exits with exit code 1; see `Master::CrashingTooOften` in `master.cc`.

**What if two servers start at the same time using the same data directory?**
The second one fails. `LockDirectory` uses `flock`; if it cannot acquire the lock after retrying for 3 seconds, it reports an error. The lock is held jointly by the workers through fork and is released only when all of them exit.

**During a normal shutdown, when is the final snapshot not written?**
When a worker exits abnormally, or is forcibly terminated after the wait timeout. At that point shared memory cannot be trusted, so the WAL is replayed on the next startup instead.

**Why is common a `.so` and ledger a `.a`? How does the executable find the `.so`?**
Common is shared by the server, client, and load-test tool, so it is a dynamic library; ledger is used only by the server. RPATH is set to `$ORIGIN/../lib`, relative to the executable's location, so the whole directory can be moved and the program still runs. You can demonstrate this live with `ldd`.

### Hands-on Verification

- Delete the line in `Replay` that skips old txids, then run `StorageTest`. (`SkipsTransactionsAlreadyInSnapshot` fails.)
- Start the server with `--failpoint mid_apply`, make one transfer, and explain each log line against the log output.

---

## C: Worker Process and IPC (easn)

In one sentence: **Multiple processes handle requests concurrently, yet every transaction is as correct as if it ran alone.**

### Assigned Files

About 1,250 lines.

| File | Lines | Contents | Must be able to explain |
| --- | ---: | --- | --- |
| `apps/server/worker.h`, `.cc` | 183 | Event loop | Order of `entries` in `Run`, `AcceptOne` |
| `apps/server/connection.h`, `.cc` | 226 | Per-connection buffers, timeouts, backpressure | `OnReady`, `CheckTimeouts`, `BeginDrain` |
| `apps/server/request_handler.h`, `.cc` | 222 | Frames in, frames out | `Handle`, `HandleLogin`, `RunTransaction` |
| `libs/ledger/shared_region.h`, `.cc` | 173 | Shared memory and mutex | `Create`, `InitializeMutex`, `LedgerLock` |
| `libs/ledger/transaction_engine.h`, `.cc` | 151 | The single entry point for executing transactions | The four steps of `Execute` |
| `libs/ledger/ledger.h`, `.cc` | 308 | Validation, application, deduplication | `ValidateTransaction`, `ApplyTransaction`, `LookupRequest` |

Tests: `connection_test.cc`, `request_handler_test.cc`, `ledger_test.cc`, `transaction_engine_test.cc` in `tests/unit/`.

Documentation: [ARCHITECTURE.md](ARCHITECTURE.md) Sections 4, 5, and 7.

### Script (Slides 7 – 8, about 240 words)

**Slide 7: Worker and IPC**

> Thank you. I am responsible for the Worker processes and IPC.
>
> Each Worker is a single-threaded event loop. It uses poll to wait for many connections at once. Every socket is non-blocking, so one slow client cannot stop the others. Clients that never log in, send half a message, or never read our replies are closed by a timeout.
>
> All Workers share one ledger in shared memory, protected by one mutex that works across processes. The mutex is robust. If its owner dies, the next Worker is told, instead of waiting forever. That Worker does not continue. It stops at once, and the recovery you just heard about begins.

**Slide 8: ACID**

> Inside the lock, a transfer has four steps. First, we check whether this request was already executed. If so, we return the old result. Second, we validate the accounts and the balance. Third, we write one record to the log and sync it. Fourth, we apply the debit and the credit. Only after that do we reply.
>
> This gives us ACID. One transfer is one log record, so it is all or nothing. We validate before writing, so the ledger stays consistent. One lock runs one transaction at a time, so they are isolated. And we sync before replying, so the result is durable.
>
> In our test, six processes run 1,800 transactions at the same time, and the total is exactly right. Next, Cyantus will present the client and our test results.

### Possible Questions

**What is the difference between `MAP_SHARED` and `PTHREAD_PROCESS_SHARED`?**
`MAP_SHARED` lets multiple processes see the same physical memory. `PTHREAD_PROCESS_SHARED` allows a mutex placed in it to be used across processes. Both are required; without the latter it is undefined behavior.

**What problem does a robust mutex solve?**
When the owner is killed with `kill -9`, it does not unlock, so other processes would wait forever. With robustness enabled, the next acquirer receives `EOWNERDEAD`.

**After receiving `EOWNERDEAD`, why not call `pthread_mutex_consistent` and continue?**
Because the ledger may have debited without crediting. We simply unlock and `FailStop`; the mutex becomes permanently unusable, other waiters receive `ENOTRECOVERABLE` and also stop, and then the master rebuilds everything. The test is `FailsStopWhenLockOwnerDied`.

**Why must the balance check be inside the lock?**
If checked outside, two workers might both see a balance of 100 and each debit 100, leaving a negative balance. The check and the debit must be one indivisible section.

**Isn't one lock for the whole ledger slow?**
It limits write throughput, and this is a deliberate trade-off: correctness is easy to prove, and deadlock is impossible. The actual bottleneck is `fdatasync`, at about two thousand per second on NVMe. The improvement direction is group commit, where multiple transactions share one sync. Simply switching to one lock per account helps little, because they still have to write to the same WAL.

**Does querying the balance also need the lock?**
Yes. Otherwise it could read a state midway through a transfer, and reading and writing the same variable concurrently is a data race anyway.

**What happens if step 3 fails?**
There are two cases. If `Write` fails, the transaction did not happen and returns `kStorageFailure`; `wal_bytes` has not advanced, so the next record will overwrite it. If `Sync` fails, there is no way to know whether the data reached disk, so we can answer neither success nor failure; therefore we `FailStop`, and the recovery flow rereads the file to decide.

**How is a request detected as a resend?**
For each `client_id`, the most recent successful transaction is remembered. If `request_id` is the same and the content is the same, the previous result is returned; different content is `REQUEST_CONFLICT`; an older ID is `STALE_REQUEST`. Remembering only one is enough because the client sends one request at a time and IDs increase monotonically.

**Will this table keep growing forever?**
No, it is a fixed 1024 × 16 slots. When the slots for a given group are full, the client with the oldest transaction is evicted. If an evicted client resends later, it is treated as a new request; this is a theoretical limitation.

**Do rejected transactions record `request_id`?**
No. Rejected transactions do not change any state, so a resend is validated again and may produce a different result if the balance has changed, but it will not double-charge.

**Why use `poll` instead of `epoll` or multiple threads?**
With 100 connections divided among 4 workers, each has only about 25 connections; `poll`'s scanning cost is tiny and the program is simpler. Switching to `epoll` only becomes worthwhile at several thousand connections.

**When four workers wait on the same listener and a connection arrives, what happens?**
Idle workers may all be woken, but only one `accept4` succeeds and the others get `EAGAIN`, which is treated as normal. This is the thundering herd, and its impact is small with few workers. Accepting only one connection per iteration spreads connections more evenly.

**What happens if a client sends requests but never reads responses?**
Once the response exceeds 256 KiB, we stop reading and processing, which is backpressure; if there is no progress for 5 seconds, the connection is closed.

**How does a Worker handle `SIGTERM`?**
Through `signalfd`, the signal becomes a file descriptor that `poll` can monitor. When received, `BeginDrain` is called: stop accepting new connections, finish requests already received, and close only after responses are sent.

**Why call `shm_unlink` immediately after creating shared memory?**
Workers inherit the mapping through fork and do not need the name. Removing the name first means that even if all processes are killed with `kill -9`, the kernel reclaims the memory automatically.

**Why call `posix_fallocate`?**
Using only `ftruncate` does not actually allocate space; if `/dev/shm` is insufficient, `SIGBUS` occurs during access. Allocating up front lets errors be reported at startup.

**Why not use `==` to compare PINs?**
`==` stops at the first differing character, allowing a character-by-character guess from response timing. `ConstantTimeEquals` takes time independent of the number of matching characters, but it stops early when lengths differ, so length can still leak.

### Fixed Bug: Heavy Pipelining Stalls

This was a real problem in member C's part of the code, and it is a good example for explaining the event loop.

Measured on 2026-12-17 with the release build: sending 600 audit requests at once on the same connection, before the fix only 212 responses were received before it stalled; after the fix all 600 were received.

- **Cause**: `ProcessFrames` pauses when pending output reaches 256 KiB. If the `Flush` in the same `OnReady` immediately drains all the data, the complete requests remaining in the decoder have no event to trigger processing: there is no pending output, so no `POLLOUT`; the client also sends no more data, so no `POLLIN`.
- **Impact**: Only clients that send many requests in a row without waiting for responses. `BankClient` sends one request at a time and does not hit this; unprocessed requests are not executed either, so accounting remains correct.
- **Fix**: After `Flush` ends the pause, `OnReady` continues processing until there are no complete frames or the data genuinely cannot be sent. Each `OnReady` reads at most 16 KiB, so the number of repetitions is bounded and it cannot occupy the event loop forever.
- **Tests**: `ResumesWhenFlushEndsPause` calls `OnReady` only when `poll` reports readiness, just like the event loop. The existing `PausesReadingWhilePeerDoesNotReceive` only tested a peer that does not receive, so it did not catch this.

### Hands-on Verification

- Change `while (!finished_ && resumed)` in `OnReady` to `if`, then run `ConnectionTest`. (`ResumesWhenFlushEndsPause` fails, with only 212 responses received.)
- Remove `LedgerLock lock(data_)` from `Execute`, then run `TransactionEngineTest`. (`ConcurrentProcessesPreserveTotal` and `FailsStopWhenLockOwnerDied` fail.)
- Swap the order of the WAL write and `ApplyTransaction` in `Execute`, and explain what happens if the system crashes in between.

---

## D: Client and Stress Testing (Cyantus_LYX)

In one sentence: **Resend safely after disconnects, and use data to prove that what the first three people built is correct.**

### Assigned Files

About 1,380 lines of C++, plus about 1,060 lines of scripts.

| File | Lines | Contents | Must be able to explain |
| --- | ---: | --- | --- |
| `libs/client/bank_client.h`, `.cc` | 305 | Automatic reconnect and resend | `Call`, `IsFinalAnswer`, `WaitBeforeRetry` |
| `apps/client/main.cc`, `commands.h`, `.cc` | 302 | Command line and interactive mode | How `RunShell` sends heartbeats, `LineReader` |
| `apps/benchmark/main.cc` | 96 | Load-test parameters | Exit code indicates whether it passed |
| `apps/benchmark/load_generator.h`, `.cc` | 348 | Multithreaded load testing | `StartGate`, `LoadThread::RunOne`, `SumBalances` |
| `apps/benchmark/report.h`, `.cc` | 156 | Statistics and output | `PercentileMs` |
| `apps/benchmark/timeline.h`, `.cc` | 175 | Time-series statistics | Why `LiveProgress` is aligned to 64 bytes |
| `scripts/benchmark.sh` | 67 | Test various worker counts and workloads | Each worker-count configuration uses a fresh data directory |
| `scripts/dashboard.py` | 516 | Live dashboard, periodically `kill -9` | Limitations of `kill_one_worker` |
| `scripts/report.py`, `report_template.html` | 480 | Generate HTML charts | How data is embedded in the template |

Tests: `tests/integration/stress_test.cc`; in `tests/support/`, `server_process` (starts a real server), `engine_fixture.h`, `temp_directory.h`, `transactions.h`.

Documentation: [BENCHMARK.md](BENCHMARK.md), [ARCHITECTURE.md](ARCHITECTURE.md) Section 8, [EVIDENCE.md](EVIDENCE.md).

### Script (Slides 9 – 12, about 240 words)

**Slide 9: Service and Client**

> Thank you. I am responsible for the client and stress testing.
>
> Users can log in, check the balance, deposit, withdraw, transfer, and see their last 32 changes with the source of the money.
>
> The hard part is a lost connection. After a timeout, the client cannot know whether the request was lost or only the reply was lost. So it reconnects and sends the same request ID again, and the server makes sure it runs only once.

**Slide 10: Tests and Results**

> We wrote 71 automated tests, and we also run them with sanitizers to find memory errors and data races.
>
> For the stress test, one hundred threads open one hundred connections. With data in memory, we reach about 444 thousand requests per second. On a real SSD, it is about 4 thousand, because every transaction waits for the disk. That is the price of not losing data.

**Slide 11: Demo (play video)**

> This is a recording of a real run. One hundred clients are sending requests, and we kill a Worker every five seconds. Each time, the throughput dips only for a moment. The Master recovers, and the clients reconnect by themselves.
>
> In our thirty-second test, we completed more than 13 million requests with zero failures, and the total balance was correct.

**Slide 12: Summary**

> To conclude: our system is correct, concurrent, and recovers from crashes. The disk sync limits our write speed, so our next step is group commit, which lets many transactions share one sync.
>
> Thank you for listening. We are happy to answer your questions.

### Possible Questions

**Why doesn't a resend double-charge?**
`Call` generates `request_id` **outside** the loop, so all attempts share the same one. The server recognizes a resend by `(client_id, request_id)` and directly returns the previous result.

**Which errors are retried and which are not?**
See `IsFinalAnswer`. Disconnects, timeouts, I/O errors, and corrupted frames are retried because the result is unknown. Definitive server answers such as insufficient balance or wrong PIN will not change on resend, so they are returned directly.

**Why discard the connection after a timeout?**
A late response might be mistaken for the response to the next request. Reconnecting avoids this, and `Exchange` also compares the response's `request_id`.

**Re-login also uses up a `request_id`; doesn't that make the resend ID stale?**
No. The server records only the IDs of **successful transactions**; logins and queries are not recorded. A resent transaction's ID is still greater than or equal to the ID remembered by the server.

**What is random wait (jitter) for?**
When the server recovers, one hundred clients reconnecting at once would cause a sudden spike. Randomly shortening the wait to 50% to 100% spreads the reconnects out.

**Why do we need `StartGate`?**
Without it, threads that start earlier begin before other connections are established, so concurrency does not reach one hundred and connection time pollutes the results. It is implemented with a mutex and two condition variables, equivalent to a barrier but with the added ability to cancel if a connection fails.

**Why are no locks needed for statistics?**
Each thread writes only its own `ThreadStats`, and the main thread merges them only after all threads have been joined. Live progress is read by another thread, so atomics are used; each `LiveProgress` is aligned to 64 bytes to avoid false sharing.

**What is p99? How is it calculated? Why not just look at the average?**
99% of requests complete within this time. `PercentileMs` sorts first, then takes the ⌈0.99 × n⌉th value. The average hides a few very slow requests; for example, on NVMe the average is 25 ms while p99 is 119 ms.

**Why use `steady_clock`?**
`system_clock` can jump due to clock adjustment, yielding incorrect or even negative times. `steady_clock` only moves forward.

**Why do 444,133 and 3,976 differ by a factor of one hundred? Which is the real result?**
The result for a real deployment is the NVMe figure of 3,976. Tmpfs lives in memory, where `fdatasync` has almost no cost; it is useful for seeing the program's own processing capacity, but data is not retained after power loss. Both are labeled in the report.

**Why doesn't adding workers speed things up on NVMe?**
All transactions wait for `fdatasync` one by one under the same lock; the bottleneck is disk sync latency, not CPU. A standalone test of appending 64 bytes plus sync on the same SSD gives about 1,600 to 2,300 per second, comparable to the `write` results.

**This is a closed-loop load test; what are its limitations?**
Each client sends the next request only after receiving a response. When the server slows down, the request rate drops too, which may underestimate latency under real traffic. Also, the client and server are on the same machine, so real network latency is absent and they compete for CPU.

**Is a correct total balance enough to prove there are no errors?**
Not completely. It can catch issues such as a half-completed transfer or double charging; but if the error happens not to change the total, such as transferring to the wrong account, it cannot catch it. That is why `FailpointTest` separately checks each account's balance and record count.

**Does 0 failures mean nobody experienced a disconnect?**
No. The connection is interrupted when a worker is `kill`ed; the client reconnects and resends automatically, and all of them ultimately succeed. The number of resends is listed separately under `retries`.

**How does the heartbeat work?**
The login response includes the server's idle timeout, and the client uses one third of it as the interval. `RunShell` uses `poll` to wait for keyboard input; if there is still no input when the time is up, it sends a heartbeat. It does not use `std::getline`, because that would read subsequent lines into its own buffer early, making them invisible to `poll`.

### Hands-on Verification

- Move the line in `Call` that generates `request_id` into the loop, run `FailpointTest`, and observe at which points double charging occurs. (`after_fsync`, `mid_apply`, `before_ack`.)
- Run `scripts/dashboard.py --kill-every 0` and press `k` to demonstrate recovery live.

---

## Common Questions: Everyone Must Know

**Please explain the complete path of one transfer from pressing Enter to seeing the result.**

| Step | Location | Owner |
| --- | --- | --- |
| 1. Parse command | `Transfer` in `commands.cc` | D |
| 2. Generate `request_id`, connect and log in if needed | `BankClient::Call` | D |
| 3. Encode, obfuscate, compute CRC | `EncodeMessage`, `EncodeFrame` | A |
| 4. `poll` reports data available | `Worker::Run` | C |
| 5. Extract frame, verify CRC | `FrameDecoder::Next` | A |
| 6. Check login, convert to transaction | `RequestHandler::Handle` | C |
| 7. Acquire lock, deduplicate, validate | `TransactionEngine::Execute` | C |
| 8. Write WAL and sync | `Wal::Write`, `Wal::Sync` | B |
| 9. Debit and credit | `ApplyTransaction` | C |
| 10. Send response | `Connection::Flush` | C |
| 11. Compare `request_id`, display result | `BankClient::Exchange`, `PrintTransaction` | D |

**What happens if `kill -9` occurs between step 8 and step 9?**
The WAL is already complete, so the transaction must take effect. When the Master rebuilds, it replays this transaction; the client reconnects and resends the same `request_id`, receives the previous result, and is not charged again.

**Which IPC mechanisms are used?**
Shared memory holds the ledger and statistics, a process-shared mutex handles synchronization, and signals are used for shutdown and for telling the Master that a child has exited (`SIGCHLD`). TCP is used between the client and server.

**Why use multiple processes instead of multiple threads?**
The course requires Master-Worker. Memory isolation between processes means one worker crashing does not directly damage other workers' private memory, and it can be detected and restarted independently; the cost is that shared data requires shared memory and cross-process locks.

**What are the current limitations of the system?**
Single machine, no replication; XOR is not encryption, and all accounts share a demo PIN; write throughput is limited by per-transaction sync; service is briefly interrupted during recovery.

**Did you write the program yourselves? How much did AI help?**
Answer honestly, and be able to explain every file you are responsible for. If asked to make a live change, first explain which tests it will affect, then make the change.
