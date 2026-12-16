# 程式碼導讀

給第一次接觸這份程式碼的組員。整體設計與理由見 [ARCHITECTURE.md](ARCHITECTURE.md)，這裡說明「程式碼在哪裡、怎麼讀、為什麼這樣寫」。

## 1. 建議的閱讀順序

1. [`libs/common/types.h`](../libs/common/types.h)：帳戶、金額、交易種類等基本型別。
2. [`libs/ledger/ledger.h`](../libs/ledger/ledger.h)：帳本的資料結構與規則，純邏輯，最容易讀。
3. [`libs/ledger/transaction_engine.cc`](../libs/ledger/transaction_engine.cc)：`Execute` 是整個專案的核心，約 60 行。
4. [`libs/protocol/messages.h`](../libs/protocol/messages.h)：client 與 server 交換的內容。
5. [`apps/server/worker.cc`](../apps/server/worker.cc) 與 [`master.cc`](../apps/server/master.cc)：process 如何運作。
6. [`libs/client/bank_client.cc`](../libs/client/bank_client.cc)：`Call` 說明重試如何運作。

## 2. 跟著一筆轉帳走一遍

執行 `bank-client transfer 2 700` 時：

| 步驟 | 位置 | 說明 |
| ---: | --- | --- |
| 1 | `apps/client/commands.cc` `Transfer` | 解析參數，呼叫 `BankClient::Transfer` |
| 2 | `libs/client/bank_client.cc` `Call` | 分配 `request_id`，必要時先連線登入 |
| 3 | `libs/client/bank_client.cc` `Exchange` | 編碼、送出、等待回應 |
| 4 | `apps/server/worker.cc` `Worker::Run` | `poll` 發現連線可讀 |
| 5 | `apps/server/connection.cc` `ProcessFrames` | `FrameDecoder` 湊齊一個 frame |
| 6 | `apps/server/request_handler.cc` `Handle` | 依 opcode 解碼，建立 `Transaction` |
| 7 | `libs/ledger/transaction_engine.cc` `Execute` | 取得 lock、去重、驗證、寫 WAL、套用 |
| 8 | `libs/ledger/ledger.cc` `ApplyTransaction` | 扣款、入帳、記錄結果 |
| 9 | `apps/server/connection.cc` `Flush` | 把回應寫回 socket |

`Execute` 的步驟順序就是 ACID 的保證，**不可以調換**：

```cpp
const LedgerLock lock(data_);                        // 取得 mutex
LookupRequest(...);                                  // 1. 重送的請求直接回傳舊結果
ValidateTransaction(...);                            // 2. 不合法的交易不留任何痕跡
storage_->wal().Write(transaction, data_->wal_bytes); // 3. 寫入 WAL
storage_->wal().Sync();                              //    fdatasync：交易從此生效
ApplyTransaction(transaction, ledger);               // 4. 最後才修改 shared memory
```

## 3. 各模組說明

### `libs/common`：基礎工具

| 檔案 | 用途 | 重點 |
| --- | --- | --- |
| `error.h` | 全專案共用的錯誤碼 | 小於 1000 的數值會傳給 client，不可更改 |
| `result.h` | `Result<T>`：值或錯誤 | 標記 `[[nodiscard]]`，忘記檢查錯誤會編譯失敗 |
| `bytes.h` | 以 big-endian 逐欄位讀寫 | `ByteReader` 讀過頭不會出界，最後檢查 `Finished()` 即可 |
| `crc32.h` | CRC32 | 可分段計算 |
| `log.h` | 日誌 | 不使用 lock，fork 後不會 deadlock |
| `option_parser.h` | 命令列與環境變數 | 三個執行檔共用 |
| `unique_fd.h` | file descriptor 的 RAII | 不需要手動 `close` |
| `types.h` | 業務型別 | 金額使用整數，不使用浮點數 |

`Result<T>` 的固定寫法：

```cpp
Result<UniqueFd> fd = net::Connect(host, port, deadline);
if (!fd.ok()) return fd.error();   // 失敗：把錯誤往上傳
Use(std::move(fd).value());        // 成功：取出值
```

### `libs/protocol`：封包格式

- `frame.h`：`EncodeFrame` 產生 frame；`FrameDecoder` 從 byte stream 切出 frame。TCP 不保留訊息邊界，所以資料先用 `Append` 累積，再反覆呼叫 `Next` 取出。
- `messages.h`：每種 message 一個 struct，`Write` 與 `Read` 的欄位順序必須一致。`EncodeMessage` 與 `DecodeMessage` 是 template，新增 message 不需要修改它們。

### `libs/net`：socket 封裝

- `socket.h`：建立連線與單次讀寫。`IoState` 把 `recv`/`send` 的回傳值與 `errno` 整理成四種情況，呼叫端用 `switch` 處理。
- `frame_stream.h`：會等待到完成或逾時的收送，供 client 使用。Server 不可使用，因為等待會卡住 event loop。

### `libs/ledger`：帳本與持久化

```mermaid
flowchart TD
  E["TransactionEngine<br/>執行交易的唯一入口"] --> L["ledger<br/>純邏輯：驗證、套用、去重"]
  E --> R["SharedRegion、LedgerLock<br/>shared memory 與 mutex"]
  E --> S["Storage<br/>recovery 與 checkpoint"]
  S --> W["Wal"]
  S --> N["snapshot"]
  S --> L
```

| 檔案 | 重點 |
| --- | --- |
| `ledger.h` | 不做 I/O。平常執行與 recovery 重放共用 `ApplyTransaction`，因此兩者結果必然相同 |
| `shared_region.h` | `LedgerLock` 發現前一個持有者死亡時，直接 `FailStop`，不嘗試修復 |
| `wal.h` | `ReadAll` 只容許最後一筆不完整，其他損毀一律視為錯誤 |
| `snapshot.h` | 寫暫存檔、`fsync`、`rename`，確保不會出現寫到一半的 snapshot |
| `storage.h` | 組合以上元件；`Recover` 是啟動與當機復原共用的路徑 |
| `failpoint.h` | 測試專用，在指定步驟對自己 `kill -9` |

### `libs/client`：`BankClient`

`Call` 把錯誤分成兩類，決定要不要重試：

- **Server 已明確回答**（餘額不足、PIN 錯誤等）：直接回傳。
- **不知道結果**（斷線、逾時）：丟棄連線，等待後重連，以**相同的** `request_id` 重送。

等待時間從 50 ms 開始加倍，最多 2 秒，並隨機縮短 0 ~ 50%，避免大量 client 同時重連。

### `apps/server`

| 檔案 | 重點 |
| --- | --- |
| `server_config.cc` | 解析並驗證設定 |
| `master.cc` | `Run` 是 signal 迴圈；`RecoverFromCrash` 與 `Shutdown` 是兩條主要流程 |
| `worker.cc` | `Run` 是 event loop |
| `connection.cc` | 單一連線的緩衝區、逾時與 backpressure |
| `request_handler.cc` | Frame 進、frame 出，不碰 socket，所以容易測試 |

### `apps/client` 與 `apps/benchmark`

- `commands.cc`：單次指令與互動模式共用 `RunCommand`。互動模式以 `poll` 等待輸入，閒置時送出心跳。
- `load_generator.cc`：每個 `LoadThread` 擁有自己的 `BankClient` 與統計資料，執行期間互不干擾；`StartGate` 讓所有連線都建立完成後才同時開始。
- `report.cc`：計算 p50/p95/p99，輸出表格與 JSON。
- `timeline.cc`：壓測進行中，每隔固定時間把各 thread 的進度寫成一行 CSV。各 thread 以 relaxed atomic 更新自己的 `LiveProgress`，並獨佔 cache line，因此不會互相等待。

### `scripts`

- `dashboard.py`：啟動 server 與壓測，經由 pipe 讀取逐時數據，並從 `/proc` 與 server 日誌取得 process 狀態；負責 `kill -9` worker process 與更新終端機畫面。
- `report.py`：整理數據，填入 `report_template.html`。
- `report_template.html`：以 JavaScript 繪製圖表，不使用外部資源。

## 4. 容易誤解的地方

**為什麼不處理 `EOWNERDEAD` 後繼續服務？** 持有 lock 的 process 死亡時，可能只扣款還沒入帳。要在原地修復，就必須判斷停在哪一步；從 WAL 重建則只有一條路徑，容易驗證。見 [ADR-0001](adr/0001-fail-stop-recovery.md)。

**為什麼 `fdatasync` 失敗要結束 process，`write` 失敗卻可以回傳錯誤？** `write` 失敗代表 record 一定不完整，下一筆會覆蓋它。`fdatasync` 失敗則無法得知資料是否已寫入磁碟，回覆成功或失敗都可能是錯的。

**為什麼 worker process 用 `_exit` 而不是 `exit`？** Child process 從 master process 複製了整份記憶體，`exit` 會執行不屬於它的清理工作。

**為什麼被拒絕的交易不記錄 `request_id`？** 它沒有改變任何狀態，重送時再判斷一次即可。

**為什麼關閉時印出的交易數，可能比 txid 少？** 統計數字在交易套用之後才增加，若 process 在這之前死亡就不會計入。統計僅供參考，帳本以 txid 為準。

## 5. 程式風格

- 以 Google C++ Style 為主，設定在 [`.clang-format`](../.clang-format)：

  ```bash
  git ls-files '*.cc' '*.h' | xargs clang-format -i
  ```

- 註解說明「為什麼」與「使用限制」，不重複程式碼已經表達的事。
- Header 的註解寫給使用者看，`.cc` 的註解寫給維護者看。
- I/O 與交易函式回傳 `Result`，不拋 exception。
- 警告視為錯誤（`-Werror`）。
