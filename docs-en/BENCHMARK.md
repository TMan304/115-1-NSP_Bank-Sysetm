# Stress Testing

## Test Methodology

`bank-benchmark` creates one thread and one connection for each client, and **all clients start simultaneously only after all connections are established**, so the concurrency level is exactly equal to `--clients`. Each client immediately sends the next request after receiving a response.

| Workload | Contents |
| --- | --- |
| `read` | 100% balance queries |
| `mixed` | 50% queries, 20% deposits, 10% withdrawals, 20% transfers |
| `write` | 100% transfers |

In addition to latency and throughput, every test verifies **the sum of all account balances = initial total + successful deposits − successful withdrawals**. If there are any errors or the total does not match, the exit code is non-zero.

## Running

```bash
cmake --preset release && cmake --build --preset release
```

Single run (the server must already be running):

```bash
build/release/bin/bank-benchmark --clients 100 --workload mixed
```

The following script tests multiple worker counts and workloads in sequence, and starts and stops the server itself. `BENCH_DATA_DIR` determines which storage device holds the ledger data:

```bash
BENCH_DATA_DIR=/dev/shm scripts/benchmark.sh build/benchmark-tmpfs
```

```bash
BENCH_DATA_DIR=/path/on/nvme scripts/benchmark.sh build/benchmark-nvme
```

## Visualization

The following two scripts require Python 3.8 or later and use only the standard library.

### Live Dashboard

```bash
scripts/dashboard.py
```

Starts a standalone server, stress-tests it with 100 connections for 30 seconds, automatically runs `kill -9` on a worker process every 5 seconds, and displays throughput, the PID, CPU, and connection count of each process, and recovery events in the terminal.

| Key | Action |
| --- | --- |
| `k` | Immediately `kill -9` a worker process |
| `q` | Abort |

- `--kill-every 0` disables automatic kills; kills are triggered only by keypress, which is suitable for live demonstrations.
- Uses tmpfs by default. Pass `--data-dir directory` to use another storage device; temporary data created by the script is deleted on exit.
- The server stops serving if it encounters more than 5 crashes within 10 seconds, so the script limits kills to at most 4 within 10 seconds.
- Raw data and the `report.html` chart are written to `build/dashboard/`.

### HTML Charts

Combines the dashboard and `scripts/benchmark.sh` results into a single HTML file that can be opened offline or printed to PDF. Hovering over a chart shows values, and the complete data can be expanded below the chart. The `--sweep` format is `name=directory`, up to three groups:

```bash
scripts/report.py -o build/report.html --run build/dashboard --sweep tmpfs=build/benchmark-tmpfs --sweep NVMe=build/benchmark-nvme
```

## Results: kill -9 During Stress Testing

100 connections, 4 worker processes, `mixed`, tmpfs. Within 30 seconds, `kill -9` was issued 5 times; 13,652,429 requests completed, **0 failures, and the balance total was correct**.

![Throughput and slowest requests during kill -9 stress testing](images/recovery.png)

- **Recovery time was 7 to 17 ms**: from the master process detecting the death until replaying WAL and starting all worker processes.
- **Affected requests waited at most about 52 ms**: this is the time observed by the client, including disconnection, backoff wait, reconnection, and resend.
- Recovery time depends on the WAL length accumulated since the last snapshot and on storage device speed; other environments will produce different results.

## Results: 100 Concurrent Connections

| Item | Test Environment |
| --- | --- |
| CPU | AMD Ryzen 5 7500F (6 cores, 12 threads) |
| Software | Linux 7.3, GCC 16, Release build |
| Connections | Client and server on the same machine, over loopback |
| Duration | 10 seconds per group; timing starts only after all connections are established |

The tests are divided into two groups with identical programs and parameters; only the data directory location differs:

| Data Directory | What It Represents | Data Retained After Power Loss |
| --- | --- | --- |
| **tmpfs** (memory) | Intrinsic processing capability of the program: protocol, event loop, IPC, and locks | **No** |
| **Internal NVMe SSD** (XFS) | Results of a real deployment, where every transaction is actually written to disk | Yes |

All tests had 0 errors, and all balance totals were correct.

### tmpfs: Intrinsic Processing Capability

`fdatasync` has almost no cost on tmpfs, so storage device effects are excluded. **These numbers do not provide durability and must not be treated as the transaction speed of a real deployment.**

| Workload | Workers | Throughput (req/s) | p50 ms | p95 ms | p99 ms |
| --- | ---: | ---: | ---: | ---: | ---: |
| read | 1 | 263,677 | 0.36 | 0.49 | 0.71 |
| read | 2 | 485,827 | 0.19 | 0.29 | 0.48 |
| read | 4 | 696,377 | 0.13 | 0.24 | 0.33 |
| read | 8 | 654,425 | 0.10 | 0.36 | 1.08 |
| mixed | 1 | 227,869 | 0.42 | 0.53 | 0.78 |
| mixed | 2 | 355,410 | 0.27 | 0.36 | 0.56 |
| mixed | 4 | 444,133 | 0.21 | 0.35 | 0.50 |
| mixed | 8 | 442,079 | 0.20 | 0.43 | 0.61 |
| write | 1 | 190,045 | 0.50 | 0.68 | 0.91 |
| write | 2 | 329,707 | 0.29 | 0.41 | 0.60 |
| write | 4 | 349,307 | 0.27 | 0.40 | 0.60 |
| write | 8 | 382,747 | 0.25 | 0.47 | 0.64 |

Complete output for 4 worker processes with `mixed`:

```text
Clients     : 100 concurrent connections
Elapsed     : 10.00 s
Completed   : 4441682 requests (0 rejected by business rules)
Throughput  : 444133 requests/s
Errors      : 0 (0.000%), retries: 0
Consistency : OK (expected total 32454360, actual 32454360)

LATENCY ms      count       mean        p50        p95        p99        max
all           4441682      0.225      0.214      0.348      0.500      2.700
balance       2221838      0.224      0.213      0.346      0.499      2.511
deposit        889303      0.226      0.215      0.350      0.501      2.604
withdraw       443532      0.226      0.215      0.349      0.500      2.700
transfer       887009      0.226      0.215      0.349      0.501      2.632
```

### Internal NVMe: Results Including Durability

The SSD model is TEAM TM8FPD001T.

| Workload | Workers | Throughput (req/s) | p50 ms | p95 ms | p99 ms |
| --- | ---: | ---: | ---: | ---: | ---: |
| read | 1 | 276,281 | 0.35 | 0.42 | 0.51 |
| read | 2 | 527,187 | 0.18 | 0.23 | 0.37 |
| read | 4 | 697,781 | 0.13 | 0.25 | 0.29 |
| read | 8 | 668,567 | 0.12 | 0.30 | 0.72 |
| mixed | 1 | 4,023 | 24.24 | 29.62 | 36.49 |
| mixed | 2 | 3,890 | 22.36 | 31.84 | 123.95 |
| mixed | 4 | 3,976 | 21.21 | 36.41 | 118.81 |
| mixed | 8 | 3,671 | 21.78 | 45.73 | 237.53 |
| write | 1 | 2,215 | 44.31 | 47.34 | 49.52 |
| write | 2 | 2,182 | 45.45 | 51.76 | 91.48 |
| write | 4 | 2,095 | 47.42 | 60.11 | 103.25 |
| write | 8 | 2,212 | 46.79 | 72.67 | 101.77 |

Complete output for 4 worker processes with `mixed`:

```text
Clients     : 100 concurrent connections
Elapsed     : 10.02 s
Completed   : 39852 requests (0 rejected by business rules)
Throughput  : 3976 requests/s
Errors      : 0 (0.000%), retries: 0
Consistency : OK (expected total 10206787, actual 10206787)

LATENCY ms      count       mean        p50        p95        p99        max
all             39852     25.123     21.215     36.414    118.815    735.394
balance         20013     24.962     20.968     36.384    117.592    475.371
deposit          8026     25.594     21.473     35.863    121.957    735.394
withdraw         3919     25.288     21.423     37.682    116.156    374.551
transfer         7894     24.973     21.333     36.551    117.135    368.891
```

### Comparison

The vertical axis is logarithmic. The two query lines almost overlap, while writes differ by about two orders of magnitude.

![Throughput and p99 latency across different worker counts](images/workers.png)

### Interpretation

- **Queries are unaffected by the storage device**: the two sets of results are similar. Going from 1 to 4 worker processes gives about a 2.5x increase, after which it plateaus; a likely reason is that the client and server share the 12 hardware threads, and all queries share a single mutex.
- **The write bottleneck is synchronization latency**: for `write` with 4 worker processes, tmpfs is about 350k TPS and NVMe is about 2,100 TPS, a difference of about 170x. The program is identical; the only difference is waiting for `fdatasync`.
- **Adding worker processes on NVMe does not speed up writes**: all transactions synchronize one by one inside the same mutex. Running "append 64 bytes + `fdatasync`" alone on the same SSD measured about 1,600 and 2,300 operations/s in two runs, comparable to the `write` results.
- **Unrelated to disk bandwidth**: each WAL record is only 64 bytes; 2,100 TPS is about 130 KiB/s, while this SSD's sequential write speed exceeds 1,600 MiB/s.
- **`mixed` on NVMe is about twice `write`**: half the requests are queries that do not require writes, but queries must still wait for the same mutex, so latency increases as well.

This is the price of correctness: every transaction is persisted before the server replies. See [ARCHITECTURE.md](ARCHITECTURE.md#8-performance-characteristics) for trade-offs and directions for improvement.

## Testing on Other Machines

Using a 48-core EPYC as an example, first make sure CMake 3.25+, Ninja, GCC, and GoogleTest are installed, then:

```bash
BENCH_WORKERS="1 2 4 8 16 32" BENCH_CLIENTS="100 500 1000" BENCH_DATA_DIR=/path/on/nvme scripts/benchmark.sh build/benchmark-epyc
```

- Point `BENCH_DATA_DIR` at the disk to test. Write results mainly reflect the disk, not the CPU.
- `read` best shows the effect of core count, but all worker processes share a single mutex, so performance is expected to plateau, or even decline, after a certain number of workers.
- With more than 1000 connections, first verify that `ulimit -n` is sufficient.
- Results are written to `build/benchmark-epyc/summary.csv`.
