# 壓力測試

## 測試方式

`bank-benchmark` 為每個 client 建立一個 thread 與一條連線，**全部連線建立完成後才同時開始**，因此並行數確實等於 `--clients`。每個 client 收到回應後立即送出下一個請求。

| Workload | 內容 |
| --- | --- |
| `read` | 100% 餘額查詢 |
| `mixed` | 50% 查詢、20% 儲值、10% 提款、20% 轉帳 |
| `write` | 100% 轉帳 |

除了 latency 與 throughput，每次測試都會驗證**所有帳戶的餘額總和 = 測試前總和 + 成功的儲值 − 成功的提款**。有錯誤或總和不符時，exit code 不為 0。

## 執行

```bash
cmake --preset release && cmake --build --preset release
```

單次測試（需先啟動 server）：

```bash
build/release/bin/bank-benchmark --clients 100 --workload mixed
```

依序測試多種 worker 數與 workload，腳本會自行啟動與關閉 server。`BENCH_DATA_DIR` 決定帳務資料放在哪個儲存裝置上：

```bash
BENCH_DATA_DIR=/dev/shm scripts/benchmark.sh build/benchmark-tmpfs
```

```bash
BENCH_DATA_DIR=/path/on/nvme scripts/benchmark.sh build/benchmark-nvme
```

## 視覺化

以下兩個腳本需要 Python 3.8 以上，只使用標準函式庫。

### 即時儀表板

```bash
scripts/dashboard.py
```

啟動獨立的 server，以 100 條連線壓測 30 秒，每 5 秒自動 `kill -9` 一個 worker process，同時在終端機顯示吞吐量、各 process 的 PID、CPU 與連線數，以及復原事件。

| 按鍵 | 作用 |
| --- | --- |
| `k` | 立即 `kill -9` 一個 worker process |
| `q` | 中止 |

- `--kill-every 0` 關閉自動 kill，只由按鍵觸發，適合現場示範。
- 預設使用 tmpfs。加上 `--data-dir 目錄` 可改用其他儲存裝置，結束後會刪除自己建立的暫存資料。
- Server 在 10 秒內遇到超過 5 次崩潰就會停止服務，因此腳本限制 10 秒內最多 kill 4 次。
- 原始數據與圖表 `report.html` 輸出到 `build/dashboard/`。

### HTML 圖表

把儀表板與 `scripts/benchmark.sh` 的結果合併成單一 HTML 檔，可離線開啟或列印成 PDF。滑鼠移到圖上會顯示數值，圖表下方可展開完整數據。`--sweep` 的格式為 `名稱=目錄`，最多三組：

```bash
scripts/report.py -o build/report.html --run build/dashboard --sweep tmpfs=build/benchmark-tmpfs --sweep NVMe=build/benchmark-nvme
```

## 結果：壓測途中 kill -9

100 條連線、4 個 worker process、`mixed`、tmpfs。30 秒內 `kill -9` 了 5 次，完成 13,652,429 個請求，**失敗 0 個，餘額總和正確**。

![壓測途中 kill -9 的吞吐量與最慢請求](images/recovery.png)

- **復原時間為 7 到 17 ms**：從 master process 偵測到死亡，到重放 WAL 並啟動全部 worker process。
- **受影響的請求最多等待約 52 ms**：這是 client 看到的時間，包含斷線、退避等待、重新連線與重送。
- 復原時間取決於 snapshot 之後累積的 WAL 長度，以及儲存裝置的速度，其他環境會有不同的結果。

## 結果：100 條並行連線

| 項目 | 測試環境 |
| --- | --- |
| CPU | AMD Ryzen 5 7500F（6 核 12 執行緒） |
| 軟體 | Linux 7.3、GCC 16、Release 建置 |
| 連線 | Client 與 server 在同一台機器，經由 loopback |
| 時間 | 每組 10 秒，全部連線建立後才開始計時 |

測試分成兩組，程式與參數完全相同，只有資料目錄的位置不同：

| 資料目錄 | 代表的意義 | 斷電後資料是否保留 |
| --- | --- | --- |
| **tmpfs**（記憶體） | 程式本身的處理能力：協定、event loop、IPC 與 lock | **否** |
| **內接 NVMe SSD**（XFS） | 實際部署的成績，每筆交易都真的寫入磁碟 | 是 |

所有測試的錯誤數皆為 0，餘額總和皆正確。

### tmpfs：程式的處理能力

`fdatasync` 在 tmpfs 上幾乎沒有成本，因此排除了儲存裝置的影響。**這組數據不具備持久性，不可當成實際部署的交易速度。**

| Workload | Worker 數 | 吞吐量（req/s） | p50 ms | p95 ms | p99 ms |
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

4 個 worker process、`mixed` 的完整輸出：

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

### 內接 NVMe：包含持久化的成績

SSD 型號為 TEAM TM8FPD001T。

| Workload | Worker 數 | 吞吐量（req/s） | p50 ms | p95 ms | p99 ms |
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

4 個 worker process、`mixed` 的完整輸出：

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

### 比較

縱軸為對數刻度。查詢的兩條線幾乎重疊，寫入則相差約兩個數量級。

![不同 worker 數的吞吐量與 p99 latency](images/workers.png)

### 解讀

- **查詢不受儲存裝置影響**：兩組結果相近。1 到 4 個 worker process 約成長 2.5 倍，之後持平，可能的原因是 client 與 server 共用 12 個硬體執行緒，而且所有查詢共用一個 mutex。
- **寫入的瓶頸是同步延遲**：4 個 worker process 的 `write`，在 tmpfs 約 35 萬 TPS，在 NVMe 約 2,100 TPS，相差約 170 倍。程式相同，差別只在等待 `fdatasync`。
- **在 NVMe 上增加 worker process 不會加快寫入**：所有交易在同一個 mutex 內逐筆同步。同一顆 SSD 單獨執行「附加 64 bytes + `fdatasync`」，兩次測得約 1,600 與 2,300 次/秒，與 `write` 的結果相當。
- **與磁碟頻寬無關**：每筆 WAL record 只有 64 bytes，2,100 TPS 約為 130 KiB/s，而這顆 SSD 的循序寫入超過 1,600 MiB/s。
- **NVMe 的 `mixed` 約為 `write` 的兩倍**：一半的請求是不需要寫入的查詢，但查詢仍須等待同一個 mutex，因此 latency 也跟著提高。

這是以「每筆交易都持久化才回覆」換取正確性的結果，取捨與改進方向見 [ARCHITECTURE.md](ARCHITECTURE.md#8-效能特性)。

## 在其他機器上測試

以 48 核心的 EPYC 為例，先確認有安裝 CMake 3.25+、Ninja、GCC 與 GoogleTest，然後：

```bash
BENCH_WORKERS="1 2 4 8 16 32" BENCH_CLIENTS="100 500 1000" BENCH_DATA_DIR=/path/on/nvme scripts/benchmark.sh build/benchmark-epyc
```

- `BENCH_DATA_DIR` 請指向要測試的磁碟。寫入結果主要反映磁碟，不是 CPU。
- `read` 最能看出核心數的效果，但所有 worker process 共用一個 mutex，預期在某個 worker 數之後持平，甚至下降。
- 超過 1000 條連線時，先確認 `ulimit -n` 足夠。
- 結果輸出到 `build/benchmark-epyc/summary.csv`。
