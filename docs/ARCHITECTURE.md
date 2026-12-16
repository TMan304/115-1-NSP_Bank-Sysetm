# 系統架構

本文說明執行時的架構、資料流與設計理由。封包格式見 [protocol.md](protocol.md)，逐檔的程式碼導讀見 [CODE_GUIDE.md](CODE_GUIDE.md)，名詞定義見 [GLOSSARY.md](GLOSSARY.md)。

## 1. 系統全貌

```mermaid
flowchart TB
  subgraph clients["Client process（multi-threaded）"]
    direction LR
    T1["client thread 1"]
    T2["client thread 2"]
    TN["client thread N"]
  end

  subgraph server["bank-server（multi-process）"]
    direction TB
    M["master process<br/>監督、recovery、關閉"]
    subgraph workers["worker process × N，各自執行 event loop"]
      direction LR
      W1["worker 1"]
      W2["worker 2"]
      WN["worker N"]
    end
    SHM[("POSIX shared memory<br/>帳本、idempotency、統計<br/>robust mutex")]
  end

  subgraph disk["資料目錄"]
    direction LR
    WAL[("wal.log")]
    SNAP[("snapshot.bin")]
  end

  clients <-->|"自訂 TCP 協定，每個 thread 一條連線"| workers
  M -.->|"fork、signal"| workers
  workers <-->|"交易與查詢"| SHM
  workers -->|"每筆交易 fdatasync，定期 snapshot"| disk
  M <-->|"recovery 與關閉時的 snapshot"| disk
```

| 課程要求 | 對應設計 |
| --- | --- |
| Client 多執行緒、至少 100 條並行連線 | `bank-benchmark`：每個 client thread 負責一條連線 |
| Server 多行程 | Preforking 的 Master-Worker |
| IPC | POSIX shared memory + process-shared robust mutex；signal 用於行程控制 |
| 自訂協定 | 16 bytes header + body，見 [protocol.md](protocol.md) |
| 共用函式庫 | `libbank_common.so`，server 與 client 共用 |
| 安全性 | CRC32、登入驗證、XOR 混淆 |
| 可靠性 | 心跳、自動重連、graceful shutdown、逾時處理、crash recovery |

## 2. 模組與相依關係

```mermaid
flowchart BT
  common["libs/common<br/>錯誤、位元組、CRC、日誌、參數"]
  protocol["libs/protocol<br/>frame 與 message"]
  net["libs/net<br/>socket 與 FrameStream"]
  ledger["libs/ledger<br/>帳本、WAL、snapshot、IPC"]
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

箭頭由使用者指向被使用者。`common`、`protocol`、`net` 編譯成 `libbank_common.so`；`ledger` 不認識網路，`protocol` 也不認識帳本的內部結構，因此兩邊可以分開開發與測試。

## 3. Server process 的分工

### Master process

不處理任何 client 請求，只負責：

1. 鎖住資料目錄、執行 recovery、建立 shared memory 與 listener。
2. fork 出 worker process。
3. 以 `sigwaitinfo` 等待 signal：`SIGCHLD` 進行 recovery，`SIGTERM`/`SIGINT` 進行 graceful shutdown。

職責少，就不容易出錯；master process 是唯一沒有其他 process 監督的部分（由 Docker restart policy 監督）。

### Worker process

每個 worker process 是單一 thread 的 event loop，以 `poll` 同時監看 signalfd、listener 與所有連線。

```mermaid
flowchart TD
  P["poll 等待事件"] --> C["處理就緒的連線：<br/>寫出舊回應、讀取、處理 frame、寫出新回應"]
  C --> T["檢查逾時"]
  T --> A{"listener 就緒？"}
  A -->|是| AC["accept 一條連線"]
  A -->|否| S{"收到 SIGTERM？"}
  AC --> S
  S -->|是| D["停止 accept，<br/>回應已收到的請求"]
  S -->|否| R["移除已結束的連線"]
  D --> R
  R --> E{"正在關閉，<br/>而且沒有連線？"}
  E -->|否| P
  E -->|是| X["以 exit code 0 結束"]
```

- 所有 worker process 共用同一個 listener，每輪只 accept 一條，讓連線自然分散。
- 一個 worker process 的 socket 全部是 nonblocking，慢的 client 不會卡住其他連線。
- 等待帳本 mutex 與 `fdatasync` 時 event loop 會暫停。這是「每筆交易都持久化、全域序列化」的代價，見[第 8 節](#8-效能特性)。

## 4. Shared memory

```mermaid
flowchart TB
  subgraph region["SharedData（libs/ledger/shared_region.h）"]
    direction TB
    MU["pthread_mutex_t mutex<br/>PROCESS_SHARED + ROBUST"]
    subgraph locked["由 mutex 保護"]
      direction TB
      POS["wal_bytes、records_since_snapshot"]
      ACC["accounts：餘額 + 最近 32 筆異動"]
      CLI["clients：每個 client 最近一筆交易"]
    end
    MET["metrics：lock-free atomic 統計"]
  end
  MU --- locked
  locked ~~~ MET
```

- `shm_open` 後立刻 `shm_unlink`，worker process 靠 fork 繼承 mapping。即使全部 process 都被 `kill -9`，kernel 也會自動回收，不會殘留在 `/dev/shm`。
- 以 `posix_fallocate` 實際配置空間。空間不足時在啟動階段就回報錯誤，而不是執行到一半收到 `SIGBUS`。
- 內容不含指標與會配置記憶體的型別，因此所有 process 看到的意義相同。

## 5. 一筆交易的流程

```mermaid
sequenceDiagram
  autonumber
  participant C as client thread
  participant W as worker process
  participant S as shared memory
  participant D as WAL
  C->>W: TRANSFER_REQ（request_id）
  W->>S: 取得 mutex
  W->>S: 查詢 (client_id, request_id)
  alt 重送的請求
    S-->>W: 先前的結果
  else 新的請求
    W->>S: 驗證帳戶、金額與餘額
    W->>D: 寫入 record
    W->>D: fdatasync
    Note over W,D: 從這裡開始，交易必定生效
    W->>S: 扣款、入帳、記錄結果
  end
  W->>S: 釋放 mutex
  W-->>C: TX_RSP（txid、餘額）
```

### ACID 如何達成

| 性質 | 作法 |
| --- | --- |
| Atomicity | 一筆交易只有一個 WAL record，並以 CRC32 判斷是否完整；完整就全部重放，不完整就全部忽略 |
| Consistency | 寫入 WAL 前先驗證；recovery 後檢查沒有負餘額，且餘額總和符合預期 |
| Isolation | 全域 mutex 讓交易逐筆執行，等同 serializable |
| Durability | `fdatasync` 成功後才回覆 client |

### Idempotency

Client 逾時的時候，無法分辨「請求沒送達」與「回應遺失」，因此只能重送。Server 為每個 `client_id` 記住最近一筆交易：

| 收到的 `request_id` | 處理 |
| --- | --- |
| 比紀錄大 | 新請求，執行 |
| 等於紀錄，內容相同 | 回傳先前的結果，不再執行 |
| 等於紀錄，內容不同 | `REQUEST_CONFLICT` |
| 比紀錄小 | `STALE_REQUEST` |

只需記住最近一筆，是因為一個 `BankClient` 同時只有一個進行中的請求，而且 `request_id` 遞增。紀錄隨 WAL 與 snapshot 一起持久化，server 重新啟動後仍然有效。

表格共有 1024 × 16 格，滿了才淘汰同一組中最久沒有交易的 client，所以記憶體用量固定。理論上，被淘汰的 client 若在之後才重送舊請求，會被當成新請求；這需要重試期間有大量其他 client 湧入同一組才會發生。

## 6. 持久化與 crash recovery

### 檔案

| 檔案 | 內容 |
| --- | --- |
| `snapshot.bin` | 完整帳本狀態，結尾為整個檔案的 CRC32 |
| `wal.log` | snapshot 之後的交易，每筆固定 64 bytes |
| `lock` | 以 `flock` 確保只有一個 server 使用此目錄 |

WAL record（big-endian）：

| 位移 | 長度 | 欄位 |
| ---: | ---: | --- |
| 0 | 4 | magic `WAL1` |
| 4 | 8 | txid |
| 12 | 8 | timestamp（Unix 毫秒） |
| 20 | 8 | client_id |
| 28 | 8 | request_id |
| 36 | 8 | amount |
| 44 | 4 | account |
| 48 | 4 | counterparty |
| 52 | 1 | type |
| 53 | 1 | fund source |
| 54 | 6 | 保留，填 0 |
| 60 | 4 | 前 60 bytes 的 CRC32 |

Snapshot 先寫到暫存檔並 `fsync`，再以 `rename` 取代舊檔，最後才清空 WAL。任何時間點中斷，磁碟上都有一份完整的 snapshot；若中斷在清空 WAL 之前，重放時會依 txid 略過已包含的交易。

### Recovery

依 [ADR-0001](adr/0001-fail-stop-recovery.md) 採用 fail-stop：

```mermaid
sequenceDiagram
  participant W1 as worker 1
  participant W2 as 其他 worker
  participant M as master process
  participant D as snapshot + WAL
  participant C as client
  W1--xW1: 交易途中死亡
  W1-->>M: SIGCHLD
  C--xW1: 連線中斷
  opt 等待 mutex 的 worker
    W2->>W2: 收到 EOWNERDEAD，立即結束
  end
  M->>W2: SIGKILL
  M->>D: 讀取 snapshot，重放 WAL
  M->>M: 檢查不變量，建立新的 shared memory
  M->>D: 寫入新的 snapshot，清空 WAL
  M->>W2: fork 新的 worker process
  C->>W2: 重新連線，以相同 request_id 重送
  W2-->>C: 正確結果（只執行一次）
```

每個死亡時間點的結果：

| 死亡時間點 | WAL | Recovery 後 | Client 重送 |
| --- | --- | --- | --- |
| 寫入 WAL 前 | 沒有 record | 沒有這筆交易 | 當成新請求執行 |
| 寫入 WAL 途中 | 不完整的 record | 忽略該 record | 當成新請求執行 |
| `fdatasync` 後 | 完整 | 重放後生效 | 回傳先前的結果 |
| 套用 shared memory 途中 | 完整 | 重放後生效 | 回傳先前的結果 |
| 回覆 client 前 | 完整 | 重放後生效 | 回傳先前的結果 |

以上都有對應的自動化測試。下列情況會拒絕啟動或停止服務，而不是猜測正確的資料：

- WAL 中間（不是最後一筆）損毀，或 txid 不連續。
- Snapshot 損毀，或有 WAL 但沒有 snapshot。
- 10 秒內 recovery 超過 5 次，此時由外部 supervisor 處理。

## 7. 連線管理

```mermaid
stateDiagram-v2
  [*] --> 等待登入: accept
  等待登入 --> 已登入: LOGIN_REQ 正確
  等待登入 --> 送完後關閉: PIN 錯誤
  等待登入 --> [*]: login timeout
  已登入 --> 已登入: 處理請求
  已登入 --> 暫停讀取: 未送出的回應達 256 KiB
  暫停讀取 --> 已登入: client 收下回應
  暫停讀取 --> [*]: write stalled
  已登入 --> [*]: idle 或 incomplete frame 逾時
  已登入 --> 送完後關閉: frame 損毀或 graceful shutdown
  送完後關閉 --> [*]
```

| 機制 | 防範的問題 |
| --- | --- |
| Login timeout | 連上後不登入，占用連線 |
| Incomplete frame 逾時 | 只送半個 frame 就停住（slowloris） |
| Idle 逾時 + 心跳 | 網路中斷後殘留的連線；正常的閒置連線則以心跳維持 |
| Backpressure + write stalled | 只送請求、不收回應，耗盡 server 記憶體 |

### Graceful shutdown

1. Master process 關閉 listener，對所有 worker process 送出 `SIGTERM`。
2. Worker process 回應已收到的請求、送完輸出後結束。
3. 全部正常結束時，master process 寫入最終 snapshot。若超過 `--shutdown-timeout-ms`，改用 `SIGKILL` 並略過 snapshot，由下次啟動時重放 WAL。

終端機的 Ctrl-C 會把 `SIGINT` 送給整個 process group。Worker process 封鎖了 `SIGINT`，所以一律由 master process 協調關閉。

## 8. 效能特性

| 操作 | 瓶頸 | 增加 worker process 是否有幫助 |
| --- | --- | --- |
| 查詢、心跳 | CPU 與網路 | 有，直到 mutex 競爭或 CPU 飽和 |
| 儲值、提款、轉帳 | 磁碟 `fdatasync` 的延遲 | 幾乎沒有 |

所有交易都在同一個 mutex 內執行 `fdatasync`，因此寫入吞吐量約等於 `1 / fdatasync 延遲`；查詢也需要同一個 mutex，所以混合負載時會跟著等待。這是 [SPEC](SPEC.md) 選擇「每筆交易 `fdatasync`、全域 mutex」的直接結果，實測數據見 [BENCHMARK.md](BENCHMARK.md)。

若要提高寫入吞吐量，依效益排序：

1. **Group commit**：多筆交易共用一次 `fdatasync`。效益最大，但需要修改 SPEC 與 ADR。
2. **預先配置 WAL**：避免每次附加都更新檔案大小，可減少每筆交易的磁碟寫入次數。
3. 使用具備斷電保護（PLP）的 SSD。

## 9. 安全性的範圍

| 機制 | 能做到 | 做不到 |
| --- | --- | --- |
| CRC32 | 偵測傳輸或儲存造成的損毀 | 防止惡意竄改 |
| XOR | 避免封包內容直接以明文出現 | 防止有心人士還原 |
| PIN 登入 | 只能操作自己的帳戶 | 示範系統的所有帳戶共用同一組 PIN |

本系統為課程專題，沒有使用 TLS，不應直接暴露在公開網路上。
