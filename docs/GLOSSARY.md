# 術語表

本專案的文件、code、issue 與 commit 使用這裡定義的詞。遇到未定義的縮寫，先補進本表再使用。

## 執行模型

| 詞 | 定義 |
| --- | --- |
| master process | 建立 listener、shared memory、WAL；fork/supervise worker processes；處理 signal 與 recovery |
| worker process | 由 master fork 出來的 child process，跑 event loop、處理多條連線 |
| client thread | client process 內的一個 thread，負責一條連線 |
| event loop | worker process 內用 `poll` 等待 I/O 事件並分派的迴圈 |
| Master-Worker | 課程文件描述的多 process 模式 |

## 交易與可靠性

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
| client_id | client 隨機產生的 64 位元識別碼，登入時提供；與 request_id 組成 idempotency key |
| request_id | client 為每個請求遞增的編號；重送時保持不變 |
| txid | server 為每筆成功交易分配的連續編號 |
| checkpoint | 寫入 snapshot 後清空 WAL |
| torn tail | WAL 結尾因中斷而不完整的 record；recovery 時忽略 |
| fund source | 資金來源；記錄在每筆異動中，供稽核使用 |
| fail-stop | 發生不可恢復錯誤時停止服務，再由 master 從 WAL/snapshot 重建 |
| recovery | 啟動時載入 snapshot、重放 WAL、忽略不完整 tail |

## 網路與協定

| 詞 | 定義 |
| --- | --- |
| protocol | application-layer wire format；本專案不使用 HTTP/WebSocket |
| frame | 一個完整的 header + body 封包 |
| header | 固定 16 bytes 的封包前置資料 |
| opcode | 請求/回應類型 |
| body | header 之後的 payload |
| payload | body 內的應用資料；依 opcode 定義 |
| codec | 編碼/解碼器；本專案指 protocol 的 body 編碼與解碼 |
| magic | 封包開頭的固定識別值；用來快速判斷是否為本協定 |
| wire format | 實際在網路上傳送的位元組格式 |
| heartbeat | client 閒置時定期送出的請求，讓 server 知道連線仍然有效 |
| pipelining | 不等待回應就連續送出多個請求 |
| backpressure | 輸出緩衝滿時停止讀取或關閉連線，避免記憶體無界成長 |
| CRC32 | 錯誤偵測 checksum；不是密碼學認證 |
| XOR | payload 混淆；不是安全加密 |
| TCP | transmission control protocol；本專案使用的傳輸層 |
| IPv4 / IPv6 | IP 位址版本；client 與 server 都支援 |
| TLS | transport layer security；本專案 non-goal |
| HTTP / WebSocket | 應用層協定；本專案不使用，改用自訂 protocol |
| AES | advanced encryption standard；本專案目前不做，若採用需 ADR |

## 基礎設施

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
