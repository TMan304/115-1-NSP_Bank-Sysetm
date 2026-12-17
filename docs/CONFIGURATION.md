# 設定

所有程式只接受命令列參數與環境變數，優先順序為：**命令列 > 環境變數 > 預設值**。參數可寫成 `--name value` 或 `--name=value`，數值超出範圍時程式會拒絕啟動。執行 `--help` 可查看相同的資訊。

> PIN 建議以環境變數提供；命令列參數會出現在 `ps` 的輸出中。

## bank-server

| 參數 | 環境變數 | 預設值 | 範圍 | 說明 |
| --- | --- | --- | --- | --- |
| `--bind` | `BANK_BIND` | `127.0.0.1` | IP 或主機名稱 | 監聽位址。Docker 映像檔改為 `0.0.0.0` |
| `--port` | `BANK_PORT` | `9000` | 1 ~ 65535 | 監聽埠號 |
| `--workers` | `BANK_WORKERS` | `4` | 1 ~ 256 | Worker process 數量 |
| `--max-connections` | `BANK_MAX_CONNECTIONS` | `1024` | 1 ~ 65536 | 每個 worker process 的連線上限 |
| `--data-dir` | `BANK_DATA_DIR` | `data` | 路徑 | WAL 與 snapshot 的目錄 |
| `--accounts` | `BANK_ACCOUNTS` | `200` | 1 ~ 4096 | 首次啟動時建立的帳戶數，帳號為 1 ~ N |
| `--initial-balance` | `BANK_INITIAL_BALANCE` | `100000` | 0 ~ 10^15 | 首次啟動時每個帳戶的餘額 |
| `--snapshot-interval` | `BANK_SNAPSHOT_INTERVAL` | `100000` | 1 ~ 10^9 | 每幾筆交易寫一次 snapshot |
| `--pin` | `BANK_PIN` | `1234` | 字串 | 示範用 PIN，所有帳戶共用 |
| `--xor-key` | `BANK_XOR_KEY` | `90` | 0 ~ 255 | Payload 混淆 key，0 代表停用 |
| `--idle-timeout-ms` | `BANK_IDLE_TIMEOUT_MS` | `30000` | 100 ~ 3600000 | 連線閒置上限 |
| `--request-timeout-ms` | `BANK_REQUEST_TIMEOUT_MS` | `5000` | 100 ~ 600000 | 登入、接收單一 frame、寫入停滯的上限 |
| `--shutdown-timeout-ms` | `BANK_SHUTDOWN_TIMEOUT_MS` | `5000` | 100 ~ 600000 | 關閉時等待 worker process 的上限 |
| `--log-level` | `BANK_LOG_LEVEL` | `info` | `debug` `info` `warn` `error` | 日誌等級 |
| `--failpoint` | `BANK_FAILPOINT` | `none` | `none` `before_wal` `after_fsync` `mid_apply` `before_ack` | **僅供測試**：第一次執行到該步驟時讓 worker process 死亡 |

`--accounts` 與 `--initial-balance` 只在資料目錄是空的時候有效。要重新建立帳本，請先停止 server 再刪除資料目錄。

Exit code：`0` 正常關閉、`1` 啟動或 recovery 失敗、`2` 參數錯誤。

## bank-client 與 bank-benchmark 共用

| 參數 | 環境變數 | 預設值 | 範圍 | 說明 |
| --- | --- | --- | --- | --- |
| `--host` | `BANK_HOST` | `127.0.0.1` | IP 或主機名稱 | Server 位址 |
| `--port` | `BANK_PORT` | `9000` | 1 ~ 65535 | Server 埠號 |
| `--pin` | `BANK_PIN` | `1234` | 字串 | 登入用 PIN |
| `--xor-key` | `BANK_XOR_KEY` | `90` | 0 ~ 255 | 必須與 server 相同 |
| `--request-timeout-ms` | `BANK_REQUEST_TIMEOUT_MS` | `5000` | 100 ~ 600000 | 單次嘗試的時間上限 |
| `--max-attempts` | `BANK_MAX_ATTEMPTS` | `10` | 1 ~ 1000 | 每個請求的嘗試次數，包含第一次 |

## bank-client

| 參數 | 環境變數 | 預設值 | 範圍 | 說明 |
| --- | --- | --- | --- | --- |
| `--account` | `BANK_ACCOUNT` | `1` | 1 ~ 4294967295 | 登入的帳戶 |

Exit code：`0` 成功、`1` 操作失敗、`2` 參數錯誤。

## bank-benchmark

| 參數 | 環境變數 | 預設值 | 範圍 | 說明 |
| --- | --- | --- | --- | --- |
| `--clients` | `BANK_BENCH_CLIENTS` | `100` | 1 ~ 10000 | 並行連線數，每條連線一個 thread |
| `--accounts` | `BANK_BENCH_ACCOUNTS` | `0` | 0 ~ 4096 | 使用帳號 1 ~ N；0 代表與 client 數相同（最少 2、最多 200） |
| `--workload` | `BANK_BENCH_WORKLOAD` | `mixed` | `mixed` `read` `write` | 見 [BENCHMARK.md](BENCHMARK.md) |
| `--duration-ms` | `BANK_BENCH_DURATION_MS` | `10000` | 100 ~ 3600000 | 測試時間 |
| `--requests` | `BANK_BENCH_REQUESTS` | `0` | 0 ~ 10^9 | 每個 client 的請求數；0 代表使用 `--duration-ms` |
| `--json` | `BANK_BENCH_JSON` | 無 | 路徑 | 另外輸出 JSON 報告 |
| `--timeline` | `BANK_BENCH_TIMELINE` | 無 | 路徑 | 測試進行中逐段寫入 CSV，供[圖表](BENCHMARK.md#視覺化)使用 |
| `--timeline-interval-ms` | `BANK_BENCH_TIMELINE_INTERVAL_MS` | `200` | 10 ~ 60000 | `--timeline` 每一行涵蓋的時間 |

Exit code：`0` 沒有錯誤且餘額總和正確、`1` 有錯誤或總和不符、`2` 參數錯誤。

## Docker Compose

| 環境變數 | 預設值 | 說明 |
| --- | --- | --- |
| `PRESET` | `release` | 建置設定，`release` 或 `debug` |
| `BUILD_JOBS` | `4` | 平行編譯數 |
| `BANK_WORKERS` | `4` | Worker process 數量 |
| `BANK_ACCOUNT` | `1` | `client` 服務登入的帳戶 |
| `BANK_PUBLISH_ADDRESS` | `127.0.0.1` | 主機上開放的位址 |
| `BANK_PUBLISH_PORT` | `9000` | 主機上開放的埠號 |
