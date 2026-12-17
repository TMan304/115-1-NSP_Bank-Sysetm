# Bank System — 專案規格

> 狀態：已依本規格以 C++17 實作，語言選擇見 `docs/adr/0002-cpp17.md`。

本文是本專案的實際規格；課程原始要求見 `docs/REQUIREMENTS.md`。名詞定義見 `docs/GLOSSARY.md`，目錄與模組邊界見 `docs/PROJECT_STRUCTURE.md`。

## 專案定位

NSP Bank System 是一套 client-server 銀行服務，重點是：

- Client 使用多 thread，支援 100 個並行連線，量測 latency 與 throughput。
- Server 使用多 process：一個 master process 管理多個 server processes；每個 server process 跑 event loop，處理多條連線。
- 自訂 application-layer protocol，不使用 HTTP/WebSocket。
- 共用狀態放在 POSIX shared memory，使用 process-shared robust mutex。
- 完整 ACID：WAL + snapshot + 每筆交易 `fdatasync`；crash 採 fail-stop recovery。

## 語言與環境

- 語言：C++17/POSIX/GCC。
- 開發環境：Ubuntu 24.04。
- CMake project：`bank_system`；namespace：`bank::*`。
- Executables：`bank-server`、`bank-client`、`bank-benchmark`。
- 建置：CMake presets； 多階段 Docker。
- 依賴：standard library + GTest。
- 不使用未定義縮寫。

## 服務範圍

- 登入握手
- 餘額查詢
- 儲值
- 提款
- 轉帳
- 稽核資金來源：查詢帳戶最近 32 筆異動，包含資金來源（現金、薪資、他行匯入、行內轉帳）與轉帳對方帳戶
- 心跳/保持連接
- 連線/請求逾時
- 優雅關閉（SIGINT、SIGTERM）
- 錯誤回應

## Server 與 Client 架構

### Server

1. Master process

   - 建立 listening socket、shared memory、WAL/snapshot。
   - 啟動時執行 recovery。
   - fork 多個 worker processes；監督、重啟、處理 SIGTERM/SIGINT。
   - 收到 SIGTERM/SIGINT 時停止接受新連線，通知 worker processes 完成進行中的請求；逾時則強制結束，最後釋放 shared memory 與 WAL。

2. Worker process

   - 每個 process 一個 event loop（`poll`）。
   - nonblocking socket、partial frame buffer、timeout、backpressure。
   - 接受連線、解碼請求、執行交易、回寫回應。
   - 不在 worker process 內建立 thread；fork 必須發生在任何 thread 建立之前。

### Client

- 多 thread；每個 thread 負責一條連線，不以單一 thread 管理多條連線。
- 統計 latency p50/p95/p99、throughput、error rate。
- 偵測斷線後逐步拉長間隔重連；未確認的請求可重送，server 以 `(client_id, request_id)` 去重。

## ACID 與可靠性

- Isolation：global process-shared robust mutex，交易序列化，提供 serializable isolation。
- Atomicity：WAL record 先寫入並 `fdatasync`，成功後才套用到 shared memory。
- Consistency：交易前檢查帳戶存在、金額合法、餘額不為負、轉帳總額守恆。
- Durability：WAL 與 snapshot 放在 persistent volume；ACK 前完成 `fdatasync`。
- Idempotency：client 提供 `(client_id, request_id)`；server 保留已處理結果，重試不重複扣款。
- Crash recovery：fail-stop。任何 server process 在交易中死亡，master 停止全部 server processes，從 snapshot + WAL 重建 shared state，再重新啟動。決策紀錄見 `docs/adr/0001-fail-stop-recovery.md`。

## 設定

- 只支援 CLI + environment variables。
- Client host 預設 `127.0.0.1`，連線到本機的 server
- Client port 預設 9000
- Server bind 預設 `127.0.0.1`
- Server port 預設 9000
- 所有設定、預設值、範圍記錄在 `docs/CONFIGURATION.md`。

## 驗收條件

- CMake Debug/Release/ASan+UBSan/TSan 均可 configure/build。
- GTest unit、integration、stress 全數通過。
- 100 個並行 client 完成測試，輸出 latency 與 throughput。
- 交易在並行下維持不變量。
- 在 WAL 寫入前、`fdatasync` 後、套用 shared memory 中、回 ACK 前 `kill -9`，重啟後資料正確且重試不重複扣款。
- Docker compose 可啟動 server + client；WAL/snapshot 使用 persistent volume。
- SIGINT/SIGTERM 可優雅關閉：無 zombie process、shared memory 與 WAL 正常關閉。
