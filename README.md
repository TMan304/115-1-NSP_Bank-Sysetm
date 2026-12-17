# NSP_Bank-Sysetm

> [English](README.en.md)

---

## 團隊分工

| 成員 | 模組 | 負責內容 |
| --- | --- | --- |
| Sajuna | A：協定與共用函式庫 | 封包格式、CRC32、XOR、socket 包裝、日誌，建置成共用的 `libbank_common.so` |
| TMan | B：Master process、復原與整合 | Prefork、信號處理、graceful shutdown、WAL 與 snapshot、crash recovery、建置系統與 Docker |
| easn | C：Worker process 與 IPC | Event loop、連線逾時、請求處理、shared memory、robust mutex、交易邏輯 |
| Cyantus_LYX | D：Client 與壓測 | 自動重連的 client、多執行緒壓測、延遲與吞吐量統計、儀表板與圖表 |

### 負責檔案

| 模組 | 程式 | 測試 | 報告章節 |
| --- | --- | --- | --- |
| A | `libs/common/`、`libs/protocol/`、`libs/net/` | `common_test`、`frame_test`、`messages_test`、`protocol_test` | 協定設計：[protocol.md](docs/protocol.md)、[ARCHITECTURE.md](docs/ARCHITECTURE.md) 第 9 節 |
| B | `apps/server/` 的 `main`、`master`、`server_config`<br/>`libs/ledger/` 的 `wal`、`snapshot`、`storage`、`file_util`、`failpoint`<br/>CMake、`docker/`、`scripts/demo.sh` | `storage_test`、`crash_recovery_test`、`lifecycle_test` | 系統架構與復原：[ARCHITECTURE.md](docs/ARCHITECTURE.md) 第 1、2、3、6 節 |
| C | `apps/server/` 的 `worker`、`connection`、`request_handler`<br/>`libs/ledger/` 的 `shared_region`、`ledger`、`transaction_engine` | `connection_test`、`request_handler_test`、`ledger_test`、`transaction_engine_test` | IPC 與鎖：[ARCHITECTURE.md](docs/ARCHITECTURE.md) 第 4、5、7 節 |
| D | `libs/client/`、`apps/client/`、`apps/benchmark/`<br/>`scripts/` 的 `benchmark.sh`、`dashboard.py`、`report.py`、`report_template.html` | `stress_test`、`tests/support/` | 效能測試：[BENCHMARK.md](docs/BENCHMARK.md)、[ARCHITECTURE.md](docs/ARCHITECTURE.md) 第 8 節 |

逐檔的分工、8 分鐘講稿（每人 2 分鐘）與口試問題見 [PRESENTATION.md](docs/PRESENTATION.md)。

各模組要擷取的畫面見 [EVIDENCE.md](docs/EVIDENCE.md) 的「截圖清單」。Docker 相關目錄的審查者見 [CODEOWNERS](.github/CODEOWNERS)。

---

## 簡介

多行程的銀行服務，使用自訂的 TCP 協定。支援登入、查詢、儲值、提款、轉帳與資金來源稽核；交易符合 ACID，在任何步驟 `kill -9` 都不會遺失或重複扣款。

```mermaid
flowchart LR
  C["client<br/>多執行緒"] <-->|自訂 TCP 協定| W["worker process × N<br/>event loop"]
  M["master process"] -.->|監督與 recovery| W
  W <--> S[("shared memory<br/>robust mutex")]
  W --> D[("WAL + snapshot")]
```

完整架構圖與設計理由見 -> [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md)

---

## 使用教程

需要 Linux、GCC、CMake 3.25+、Ninja 與 GoogleTest。也可以使用 Docker，見 [docs/build.md](docs/build.md)。

### Release Build

```bash
cmake --preset release && cmake --build --preset release
```

### Debug Build 與測試

```bash
cmake --preset debug && cmake --build --preset debug && ctest --preset debug
```

### Server 啟動

```bash
build/release/bin/bank-server
```

預設監聽 `127.0.0.1:9000`，建立 200 個帳戶（每戶 100000），資料存放在 `data/`。以 Ctrl-C 優雅關閉。

### Client 啟動

互動模式：

```bash
build/release/bin/bank-client --account 1 shell
```

單一指令：

```bash
build/release/bin/bank-client --account 1 transfer 2 500
```

### 壓力測試

```bash
build/release/bin/bank-benchmark --clients 100
```

### 可靠性示範

逐項示範登入、當機復原、心跳與 graceful shutdown：

```bash
scripts/demo.sh
```

即時儀表板，在壓測途中持續 `kill -9` worker process（按 `k` 手動觸發）：

```bash
scripts/dashboard.py
```

![壓測途中 kill -9 的吞吐量與最慢請求](docs/images/recovery.png)

圖表與數據解讀見 -> [docs/BENCHMARK.md](docs/BENCHMARK.md)

所有參數見 -> [docs/CONFIGURATION.md](docs/CONFIGURATION.md)

---

## 資料索引

狀態分為「既有」、「待新增」與「唯讀」。

### 規範與需求

| 文件 | 狀態 | 作用 |
| --- | --- | --- |
| [`docs/REQUIREMENTS.md`](docs/REQUIREMENTS.md) | 唯讀 | 課程原始要求 |
| [`docs/SPEC.md`](docs/SPEC.md) | 既有 | 本專案實際規格、範圍、驗收條件 |
| [`docs/GLOSSARY.md`](docs/GLOSSARY.md) | 既有 | 術語與縮寫：避免歧義 |
| [`docs/TEAM_GUIDE.md`](docs/TEAM_GUIDE.md) | 既有 | 開發規範 |
| [`docs/protocol.md`](docs/protocol.md) | 既有 | 溝通協議：封包定義及 Server 與 Client 的溝通定義 |
| [`docs/build.md`](docs/build.md) | 既有 | 建置環境：本機與 Docker 的建置方式、常見問題 |
| [`docs/CONFIGURATION.md`](docs/CONFIGURATION.md) | 既有 | 啟動參數、環境變數的預設值及合法值 |

### 實作功能

| 文件 | 狀態 | 作用 |
| --- | --- | --- |
| [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) | 既有 | 架構圖、資料流、設計理由 |
| [`docs/CODE_GUIDE.md`](docs/CODE_GUIDE.md) | 既有 | 程式碼導讀與各檔案說明 |
| [`docs/PROJECT_STRUCTURE.md`](docs/PROJECT_STRUCTURE.md) | 既有 | 目錄與 CMake target |
| [`docs/PRESENTATION.md`](docs/PRESENTATION.md) | 既有 | 檔案級分工、講稿與口試準備 |
| [`docs/TESTING.md`](docs/TESTING.md) | 既有 | 測試方式與驗收條件對照 |
| [`docs/BENCHMARK.md`](docs/BENCHMARK.md) | 既有 | 壓測方式、結果與解讀 |
| [`docs/EVIDENCE.md`](docs/EVIDENCE.md) | 既有 | 安全性與可靠性的執行證明 |

### 決策與協作

| 文件 | 狀態 | 作用 |
| --- | --- | --- |
| [`docs/adr/`](docs/adr/) | 既有 | 關鍵決策與理由 |
| [`CODEOWNERS`](.github/CODEOWNERS) | 既有 | 目錄責任 |
| [`docs/agents/`](docs/agents/) | 既有 | agent 首要參考文件 |
| [`AGENTS.md`](AGENTS.md) | 既有 | agent 讀取入口 |
