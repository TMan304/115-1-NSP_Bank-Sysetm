# Security and Reliability: Execution Evidence

The following is the actual output of [`scripts/demo.sh`](../scripts/demo.sh), which you can reproduce yourself:

```bash
cmake --preset release && cmake --build --preset release
```

```bash
scripts/demo.sh
```

> The execution screens for the screenshot checklist have been placed below the corresponding sections.

For the design rationale, see Sections 5, 6, 7, and 9 of [ARCHITECTURE.md](ARCHITECTURE.md).

## Screenshot Checklist

Module codes correspond to "Team Responsibilities" in [README](../README.en.md). "Demo script" refers to section numbers in the output of `scripts/demo.sh`; all other commands use the default port 9000 and require the server to be started first.

| # | Module | What It Proves | Procedure |
| ---: | --- | --- | --- |
| 1 | B | Server and client link the same dynamic library | `ldd build/release/bin/bank-server build/release/bin/bank-client`, find `libbank_common.so` |
| 2 | D | Latency, throughput, and consistency with 100 concurrent connections | `build/release/bin/bank-benchmark --clients 100`, or the final screen of `scripts/dashboard.py` |
| 3 | C | Multiple processes transact concurrently with the total unchanged | `ctest --preset release -R ConcurrentProcesses -V` |
| 4 | B | 1 master process and 4 worker processes | Section 1 of the demo script |
| 5 | B | Uses shared memory while running; no residue after shutdown | While running: `grep bank_system /proc/<master PID>/maps`; after shutdown: Section 6 of the demo script |
| 6 | A | Corrupted frames are rejected by CRC32 | `ctest --preset release -R "BitFlip\|CorruptFrame"` |
| 7 | C | Connection is closed after 5 seconds if no login occurs | `nc 127.0.0.1 9000`, `login timeout` appears in the server log |
| 8 | B | Worker process killed with `kill -9` during a transfer; amounts correct after recovery | Section 4 of the demo script |
| 9 | A | Packet payload is not plaintext | `sudo tcpdump -i lo -X port 9000` while running `bank-client balance`: PIN `1234` cannot be found in the login packet. Control: add `--xor-key 0` to both server and client, and `1234` becomes visible |

Item 5 cannot be observed with `ls /dev/shm`: shared memory is `shm_unlink`ed immediately after creation, so its name does not remain in the directory; therefore, no residue remains even if the server is killed with `kill -9`.

## Shared Library: Server and Client Link the Same Dynamic Library

```bash
ldd build/release/bin/bank-server build/release/bin/bank-client
```

![Server and client both link libbank_common.so](images/evidence-01-shared-library.png)

## Startup: 1 Master Process and 4 Worker Processes

`PPID` shows that all 4 worker processes are child processes of the master process.

```text
[2026-12-17 05:20:35.618][71601][INFO ][storage.cc:92] created new ledger with 200 accounts
[2026-12-17 05:20:35.618][71601][INFO ][storage.cc:56] replayed 0 transactions from WAL, last txid 0
[2026-12-17 05:20:35.618][71601][INFO ][master.cc:99] listening on 127.0.0.1:19200 with 4 workers
    PID    PPID STAT COMMAND
  71601   71597 S<   build/release/bin/bank-server --data-dir /tmp/…
  71603   71601 S<   build/release/bin/bank-server --data-dir /tmp/…
  71604   71601 S<   build/release/bin/bank-server --data-dir /tmp/…
  71605   71601 S<   build/release/bin/bank-server --data-dir /tmp/…
  71606   71601 S<   build/release/bin/bank-server --data-dir /tmp/…
```

![1 master process and 4 worker processes](images/evidence-04-processes.png)

## Login Authentication: Wrong PIN Is Rejected

A nonexistent account produces the same error, so it does not leak which accounts exist.

```text
$ bank-client --pin 0000 balance
error: AUTH_FAILED: wrong account or PIN
```

## Basic Operations

```text
$ bank-client deposit 500 payroll
OK txid=1 balance=100500
$ bank-client withdraw 200
OK txid=2 balance=100300
```

## Concurrent Transactions: Multiple Processes Transact Simultaneously with the Total Unchanged

```bash
ctest --preset release -R ConcurrentProcesses -V
```

![Total remains unchanged when multiple processes transact concurrently](images/evidence-03-concurrent-processes.png)

## Crash Recovery: Worker Killed with kill -9 After Debit and Before Credit

The worker process dies after the debit and before the credit. The master process rebuilds state from the WAL, and the client resends automatically; both accounts have only one transfer with txid 3, so no amount is lost or duplicated.

```text
$ bank-client transfer 2 700
[2026-12-17 05:20:35.675][71603][WARN ][failpoint.cc:30] failpoint reached, killing this process
[2026-12-17 05:20:35.675][71601][WARN ][master.cc:173] worker pid=71603 killed by signal 9
[2026-12-17 05:20:35.675][71601][WARN ][master.cc:139] starting fail-stop recovery
[2026-12-17 05:20:35.677][71601][INFO ][storage.cc:56] replayed 3 transactions from WAL, last txid 3
[2026-12-17 05:20:35.678][71601][INFO ][master.cc:147] recovery complete, 4 workers running
OK txid=3 balance=99600
(client reconnected and resent automatically; audit confirms transfer ran once)
$ bank-client audit
TXID     TIME                TYPE      SOURCE    COUNTERPARTY        DELTA      BALANCE
3        2026-12-17 05:20:35 transfer  -                    2         -700        99600
2        2026-12-17 05:20:35 withdraw  -                    -         -200       100300
1        2026-12-17 05:20:35 deposit   payroll              -         +500       100500
$ bank-client --account 2 audit
TXID     TIME                TYPE      SOURCE    COUNTERPARTY        DELTA      BALANCE
3        2026-12-17 05:20:35 transfer  internal             1         +700       100700
```

![Worker killed with kill -9 during a transfer; amounts correct after recovery](images/evidence-08-crash-recovery.png)

## Heartbeat: Idle Timeout Is 3 Seconds; Connection Still Usable After 7 Seconds Idle

The idle time exceeds the limit, but interactive mode automatically sends heartbeats, so the connection is not dropped.

```text
Connected. Type 'help' for commands, 'quit' to leave.
bank> balance=99600
bank> balance=99600
bank>
```

## Shared Memory in Use

While running, shared memory can be seen in the master process's memory mappings:

```bash
grep bank_system /proc/<master PID>/maps
```

![Shared memory in use](images/evidence-05-shared-memory.png)

## Graceful Shutdown: SIGINT

All worker processes exit normally, with no zombie processes and no leftover shared memory.

```text
[2026-12-17 05:20:42.712][71601][INFO ][master.cc:56] received SIGINT, shutting down
[2026-12-17 05:20:42.713][71601][INFO ][master.cc:236] served 24 requests on 9 connections: 2 transactions, 1 duplicates
[2026-12-17 05:20:42.713][71601][INFO ][master.cc:242]   worker 0 handled 6 requests
[2026-12-17 05:20:42.713][71601][INFO ][master.cc:242]   worker 1 handled 13 requests
[2026-12-17 05:20:42.713][71601][INFO ][master.cc:242]   worker 2 handled 0 requests
[2026-12-17 05:20:42.713][71601][INFO ][master.cc:242]   worker 3 handled 5 requests
[2026-12-17 05:20:42.713][71601][INFO ][master.cc:227] shutdown complete
server exit code: 0
remaining processes: 0
remaining shared memory: 0
```

![No leftover processes or shared memory after graceful shutdown](images/evidence-05-shared-memory-after.png)

## Restart: Data Still Exists

After restarting, state is restored from the snapshot, and both balances and txids are correct.

```text
[2026-12-17 05:20:42.728][71627][INFO ][storage.cc:56] replayed 0 transactions from WAL, last txid 3
[2026-12-17 05:20:42.729][71627][INFO ][master.cc:99] listening on 127.0.0.1:19200 with 4 workers
$ bank-client balance
balance=99600
```

## 100 Concurrent Connections

```bash
build/release/bin/bank-benchmark --clients 100
```

![Latency, throughput, and consistency with 100 concurrent connections](images/evidence-02-benchmark.png)

## Crash Recovery Under Heavy Load

While 100 connections continuously send requests, a worker process is killed with `kill -9` every 5 seconds; no requests fail, and the balance total remains correct. See [BENCHMARK.md](BENCHMARK.md#results-kill--9-during-stress-testing) for an explanation of the data.

```bash
scripts/dashboard.py
```

![Throughput and slowest requests during kill -9 stress testing](images/recovery.png)

## Integrity Check: CRC32

Corrupted frames are not easy to demonstrate directly in a terminal, so tests are used as proof: `FrameTest.DetectsEverySingleBitFlip` flips every bit in a frame one by one and confirms that all are rejected; `ProtocolTest.CorruptFrameGetsErrorThenClose` confirms that a real server reports `INVALID_FRAME` and closes the connection.

```bash
ctest --preset release -R "BitFlip|CorruptFrame"
```

![Corrupted frames rejected by CRC32](images/evidence-06-crc32.png)

## Packet Payload Is Not Plaintext

With the default XOR key 90, the PIN `1234` cannot be found in the login packet; in the control group, adding `--xor-key 0` to both server and client makes the plaintext `1234` visible.

```bash
sudo tcpdump -i lo -X 'tcp port 9000 and tcp[tcpflags] & tcp-push != 0 and dst port 9000' -c 1
bank-client balance
```

![Packet payload is not plaintext](images/evidence-09-payload-obfuscation.png)

## Timeout Handling

### Connection Closed After 5 Seconds Without Login

```bash
nc 127.0.0.1 9000
```

![Connection with no login; login timeout appears in the server log](images/evidence-07-login-timeout.png)

```bash
ctest --preset release -R "NeverLogsIn|IncompleteFrame|NeverReads|IdleTimeout"
```

| Test | Scenario |
| --- | --- |
| `ClosesConnectionThatNeverLogsIn` | Connects without logging in |
| `ClosesConnectionWithIncompleteFrame` | Sends only half a frame |
| `ClosesClientThatNeverReads` | Sends requests but never reads responses |
| `ClosesAfterIdleTimeout` | Idle for too long |
