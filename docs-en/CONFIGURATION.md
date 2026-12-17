# Configuration

All programs accept only command-line arguments and environment variables, with priority: **command line > environment variable > default value**. Arguments may be written as `--name value` or `--name=value`; the program refuses to start if a numeric value is out of range. Run `--help` to view the same information.

> PIN is recommended to be provided via environment variable; command-line arguments appear in `ps` output.

## bank-server

| Argument | Environment Variable | Default | Range | Description |
| --- | --- | --- | --- | --- |
| `--bind` | `BANK_BIND` | `127.0.0.1` | IP or hostname | Listen address. The Docker image changes it to `0.0.0.0` |
| `--port` | `BANK_PORT` | `9000` | 1 ~ 65535 | Listen port |
| `--workers` | `BANK_WORKERS` | `4` | 1 ~ 256 | Number of worker processes |
| `--max-connections` | `BANK_MAX_CONNECTIONS` | `1024` | 1 ~ 65536 | Connection limit per worker process |
| `--data-dir` | `BANK_DATA_DIR` | `data` | Path | Directory for WAL and snapshot |
| `--accounts` | `BANK_ACCOUNTS` | `200` | 1 ~ 4096 | Number of accounts created on first startup; account numbers are 1 ~ N |
| `--initial-balance` | `BANK_INITIAL_BALANCE` | `100000` | 0 ~ 10^15 | Balance of each account on first startup |
| `--snapshot-interval` | `BANK_SNAPSHOT_INTERVAL` | `100000` | 1 ~ 10^9 | Write a snapshot every N transactions |
| `--pin` | `BANK_PIN` | `1234` | String | Demo PIN, shared by all accounts |
| `--xor-key` | `BANK_XOR_KEY` | `90` | 0 ~ 255 | Payload obfuscation key; 0 disables it |
| `--idle-timeout-ms` | `BANK_IDLE_TIMEOUT_MS` | `30000` | 100 ~ 3600000 | Connection idle limit |
| `--request-timeout-ms` | `BANK_REQUEST_TIMEOUT_MS` | `5000` | 100 ~ 600000 | Limit for login, receiving a single frame, and stalled writes |
| `--shutdown-timeout-ms` | `BANK_SHUTDOWN_TIMEOUT_MS` | `5000` | 100 ~ 600000 | Limit for waiting on worker processes during shutdown |
| `--log-level` | `BANK_LOG_LEVEL` | `info` | `debug` `info` `warn` `error` | Log level |
| `--failpoint` | `BANK_FAILPOINT` | `none` | `none` `before_wal` `after_fsync` `mid_apply` `before_ack` | **For testing only**: make the worker process die the first time execution reaches that step |

`--accounts` and `--initial-balance` are only effective when the data directory is empty. To re-create the ledger, stop the server and then delete the data directory.

Exit codes: `0` normal shutdown, `1` startup or recovery failure, `2` invalid argument.

## Shared by bank-client and bank-benchmark

| Argument | Environment Variable | Default | Range | Description |
| --- | --- | --- | --- | --- |
| `--host` | `BANK_HOST` | `127.0.0.1` | IP or hostname | Server address |
| `--port` | `BANK_PORT` | `9000` | 1 ~ 65535 | Server port |
| `--pin` | `BANK_PIN` | `1234` | String | PIN for login |
| `--xor-key` | `BANK_XOR_KEY` | `90` | 0 ~ 255 | Must match the server |
| `--request-timeout-ms` | `BANK_REQUEST_TIMEOUT_MS` | `5000` | 100 ~ 600000 | Time limit for a single attempt |
| `--max-attempts` | `BANK_MAX_ATTEMPTS` | `10` | 1 ~ 1000 | Number of attempts per request, including the first |

## bank-client

| Argument | Environment Variable | Default | Range | Description |
| --- | --- | --- | --- | --- |
| `--account` | `BANK_ACCOUNT` | `1` | 1 ~ 4294967295 | Account to log in with |

Exit codes: `0` success, `1` operation failed, `2` invalid argument.

## bank-benchmark

| Argument | Environment Variable | Default | Range | Description |
| --- | --- | --- | --- | --- |
| `--clients` | `BANK_BENCH_CLIENTS` | `100` | 1 ~ 10000 | Number of concurrent connections, one thread per connection |
| `--accounts` | `BANK_BENCH_ACCOUNTS` | `0` | 0 ~ 4096 | Use accounts 1 ~ N; 0 means the same as the number of clients (minimum 2, maximum 200) |
| `--workload` | `BANK_BENCH_WORKLOAD` | `mixed` | `mixed` `read` `write` | See [BENCHMARK.md](BENCHMARK.md) |
| `--duration-ms` | `BANK_BENCH_DURATION_MS` | `10000` | 100 ~ 3600000 | Test duration |
| `--requests` | `BANK_BENCH_REQUESTS` | `0` | 0 ~ 10^9 | Number of requests per client; 0 means use `--duration-ms` |
| `--json` | `BANK_BENCH_JSON` | None | Path | Also output a JSON report |
| `--timeline` | `BANK_BENCH_TIMELINE` | None | Path | Write CSV incrementally during the test for use with [charts](BENCHMARK.md#visualization) |
| `--timeline-interval-ms` | `BANK_BENCH_TIMELINE_INTERVAL_MS` | `200` | 10 ~ 60000 | Time span covered by each line of `--timeline` |

Exit codes: `0` no errors and balance total is correct, `1` errors exist or total does not match, `2` invalid argument.

## Docker Compose

| Environment Variable | Default | Description |
| --- | --- | --- |
| `PRESET` | `release` | Build configuration, `release` or `debug` |
| `BUILD_JOBS` | `4` | Number of parallel compilation jobs |
| `BANK_WORKERS` | `4` | Number of worker processes |
| `BANK_ACCOUNT` | `1` | Account used for login by the `client` service |
| `BANK_PUBLISH_ADDRESS` | `127.0.0.1` | Address exposed on the host |
| `BANK_PUBLISH_PORT` | `9000` | Port exposed on the host |
