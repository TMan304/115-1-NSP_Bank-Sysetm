# 術語表

本專案的文件、code、issue 與 commit 使用這裡定義的詞。遇到未定義的縮寫，先補進本表再使用。

## 1. 專案與命名

| 詞 | 定義 |
| --- | --- |
| NSP | 課程/專案識別碼；只出現在專案名稱與文件，不用於 code namespace |
| `bank_system` | CMake project 名稱 |
| `bank::*` | C++ namespace；例如 `bank::net`、`bank::protocol` |
| `bank-server` / `bank-client` / `bank-benchmark` | 執行檔名稱 |

## 2. 執行模型

| 詞 | 定義 |
| --- | --- | --- |
| master process | 建立 listener、shared memory、WAL；fork/supervise server processes；處理 signal 與 recovery |
| server process | 由 master fork 出來的 child process；跑 event loop、處理多條連線；不是 thread |
| client thread | client process 內的一個 thread；負責一條連線 |
| event loop | server process 內用 `poll` 等待 I/O 事件並分派的迴圈 |
| Master-Worker | 課程文件描述的多 process 模式；本專案的 master process 對應 master，server process 對應 worker |

## 3. 交易與可靠性

| 詞 | 定義 |
| --- | --- |
| ACID | Atomicity、Consistency、Isolation、Durability |
| transaction | 一組不可分割的帳戶操作；例如轉帳的 debit + credit |
| serializable | 並行交易的結果等同某個序列執行順序 |
| WAL | write-ahead log；先寫入 log 並持久化，再套用狀態 |
| snapshot | 某一時點的完整狀態檔；與 WAL 一起用於 recovery |
| ledger | 帳本；所有帳戶與交易變動的紀錄 |
| fdatasync | 要求 OS 將資料落到持久儲存 |
| idempotency | 同一請求重試多次，結果與執行一次相同 |
| fail-stop | 發生不可恢復錯誤時停止服務，再由 master 從 WAL/snapshot 重建 |
| recovery | 啟動時載入 snapshot、重放 WAL、忽略不完整 tail |

## 4. 網路與協定

| 詞 | 定義 |
| --- | --- |
| protocol | application-layer wire format；本專案不使用 HTTP/WebSocket |
| header | 固定 16 bytes 的封包前置資料 |
| opcode | 請求/回應類型 |
| body | header 之後的 payload |
| codec | 編碼/解碼器；本專案指 protocol 的 body 編碼與解碼 |
| magic | 封包開頭的固定識別值；用來快速判斷是否為本協定 |
| wire format | 實際在網路上傳送的位元組格式 |
| backpressure | 輸出緩衝滿時停止讀取或關閉連線，避免記憶體無界成長 |
| CRC32 | 錯誤偵測 checksum；不是密碼學認證 |
| XOR | payload 混淆；不是安全加密 |
| TCP | transmission control protocol；本專案使用的傳輸層 |
| IPv4 / IPv6 | IP 位址版本；client 與 server 都支援 |
| TLS | transport layer security；本專案 non-goal |
| HTTP / WebSocket | 應用層協定；本專案不使用，改用自訂 protocol |
| AES | advanced encryption standard；本專案目前不做，若採用需 ADR |

## 5. 基礎設施

| 詞 | 定義 |
| --- | --- |
| IPC | inter-process communication |
| shared memory | 多 process 共用的記憶體區段 |
| robust mutex | process-shared pthread mutex；owner 死亡時可偵測並恢復 |
| CMake preset | 固定的 configure/build 設定組合，例如 debug/release/asan |
| target | CMake 的 build 單位 |
| GTest | GoogleTest；C++ 測試框架 |
| Result | 回傳值或錯誤的型別；不拋 exception 的 I/O 與交易函式使用 |
| fixture | 測試前後準備與清理的共用程式或資料 |
| failpoint | 測試時刻意注入錯誤的點，用來驗證錯誤處理與 recovery |
| I/O | input/output；檔案、socket 等輸入輸出 |
| signal | 作業系統通知 process 的事件，例如 SIGTERM、SIGINT |
| POSIX | portable operating system interface；本專案使用的系統 API 標準 |
| RAII | resource acquisition is initialization；C++ 以物件生命週期管理資源 |
| ADR | architecture decision record；`docs/adr/` 下的決策紀錄 |
| CI | continuous integration；`.github/workflows/` 自動建置與測試 |
| ASan / UBSan / TSan | address / undefined behavior / thread sanitizer |
| SLO | service level objective；stress test 的驗收目標 |
| SIGTERM / SIGINT | 終止 / 中斷 signal；master 用來 graceful shutdown |
