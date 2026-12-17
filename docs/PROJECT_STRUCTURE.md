# 專案結構

本文說明每個目錄放什麼。執行時行為見 [ARCHITECTURE.md](ARCHITECTURE.md)，各檔案的說明見 [CODE_GUIDE.md](CODE_GUIDE.md)，文件清單見 `README.md` 的「資料索引」。

## 目錄樹

| 目錄 | 用途 |
| --- | --- |
| `libs/common/` | 錯誤處理、序列化、CRC32、日誌、參數解析 |
| `libs/protocol/` | 自訂協定的 frame 與 message |
| `libs/net/` | TCP socket 封裝 |
| `libs/ledger/` | 帳本、WAL、snapshot、shared memory |
| `libs/client/` | 會自動重連與重送的 `BankClient` |
| `apps/server/` | `bank-server` |
| `apps/client/` | `bank-client` |
| `apps/benchmark/` | `bank-benchmark` |
| `tests/unit/` | 不啟動 server 的測試 |
| `tests/integration/` | 啟動真正 server 的測試，包含壓力測試 |
| `tests/support/` | 測試共用的 helper |
| `cmake/` | CMake 共用設定 |
| `docker/` | 容器與部署 |
| `scripts/` | 壓測、示範、即時儀表板與圖表腳本 |
| `docs/` | 文件 |

## CMake target

| Target | 種類 | 內容 |
| --- | --- | --- |
| `bank_common` | 動態函式庫（`.so`） | `common`、`protocol`、`net`，server 與 client 共用 |
| `bank_ledger` | 靜態函式庫（`.a`） | `ledger`，只有 server 使用 |
| `bank_client` | 靜態函式庫（`.a`） | `client` |
| `bank_server_core` | 靜態函式庫（`.a`） | `apps/server` 除了 `main.cc`，供測試連結 |
| `bank-server`、`bank-client`、`bank-benchmark` | 執行檔 | |
| `unit_tests`、`integration_tests` | 執行檔 | |

Include 路徑以 `libs/` 為根目錄，例如 `#include "ledger/wal.h"`。
