# NSP_Bank-Sysetm

---

## 團隊分工

| 成員 | 負責 |
| --- | --- |
| Sajuna | 協定與函式庫 |
| 王界誠 | 倉庫維護 |
| Cyantus_LYX | 主機端 |
| easn | 客戶端與壓測 |

詳細分工範圍見 -> [docs/CODEOWNERS](`docs/CODEOWNERS`)

---

## 使用教程

### Release Build

```bash
# 待 CMakePresets.json 建立後補上
```

### Debug Build

```bash
# 待 CMakePresets.json 建立後補上
```

### Server 啟動

```bash
```

### Client 啟動

```bash
```

所有啟動參數表見 -> [docs/CONFIGURATION.md](docs/CONFIGURATION.md)  
詳細編譯/建置設定見 -> [docs/BUILD.md](docs/BUILD.md)

---

## 資料索引

本索引列出目前與預計維護的文件，狀態分為「既有」、「待新增」與「唯讀」。

### 規範與需求

| 文件 | 狀態 | 作用 |
| --- | --- | --- |
| [`docs/REQUIREMENTS.md`](docs/REQUIREMENTS.md) | 唯讀 | 課程原始要求 |
| [`docs/SPEC.md`](docs/SPEC.md) | 既有 | 本專案實際規格、範圍、驗收條件 |
| [`docs/GLOSSARY.md`](docs/GLOSSARY.md) | 既有 | 術語與縮寫：避免歧義 |
| [`docs/PROJECT_STRUCTURE.md`](docs/PROJECT_STRUCTURE.md) | 既有 | 架構樹：每個目錄的作用、依賴規則 |
| `docs/ARCHITECTURE.md` | 待新增 | 執行時架構：module 依賴、資料流、fail-stop recovery |
| `docs/WIRE_PROTOCOL.md` | 待新增 | 網路安全性：封包定義以及如何處理 |
| `docs/CONFIGURATION.md` | 待新增 | 參數定義：啟動參數、環境變數的預設值及合法值 |
| `docs/ACID.md` | 待新增 | 交易模式定義：一筆交易該如何正確進行 |
| `docs/BUILD.md` | 待新增 | 建置環境：詳細的編譯設定及如何使用 |
| `docs/DEMO.md` | 待新增 | 執行時期截圖與展示步驟，繳交作業用 |

### 實作功能

| 功能 | 文件 | 作用 |
| --- | --- | --- |
| 1 | 2 | 3 |

### 決策與協作

| 文件 | 狀態 | 作用 |
| --- | --- | --- |
| [`docs/adr/`](docs/adr/) | 既有 | 關鍵決策與理由 |
| `docs/TEAM_GUIDE.md` | 待新增 | 開發規範 |
| `CODEOWNERS` | 待新增 | 目錄責任 |
| [`docs/agents/`](docs/agents/) | 既有 | agent 首要參考文件 |
| [`AGENTS.md`](AGENTS.md) | 既有 | agent 讀取入口 |

### 建置、測試與部署

| 路徑 | 狀態 | 相關文件 |
| --- | --- | --- |
| `CMakeLists.txt`、`CMakePresets.json`、`cmake/` | 待新增 | [docs/BUILD.md](docs/BUILD.md) |
| `docker/Dockerfile`、`docker/compose.yaml`、`.env.example` | 待新增 | [docs/BUILD.md](docs/BUILD.md) |
| `.github/workflows/ci.yml` | 待新增 | [docs/TEAM_GUIDE.md](docs/TEAM_GUIDE.md) |
| `.clang-format`、`.clang-tidy`、`.editorconfig` | 待新增 | [docs/TEAM_GUIDE.md](docs/TEAM_GUIDE.md) |
| `.dockerignore` | 待新增 | [docs/BUILD.md](docs/BUILD.md) |
| `.gitignore` | 既有 | 這要解釋嗎(´･ω･`) |

### 維護規則

- 實作任何新功能：更新 `docs/CODEOWNERS`，並撰寫相關說明/操作文件。
- 任何業務邏輯變更：更新 `docs/ARCHITECTURE.md`。
- 任何封包格式變更：更新 `docs/WIRE_PROTOCOL.md`，同步 bump protocol version，再改 code。
- 任何 runtime 設定變更：更新 `docs/CONFIGURATION.md`，`--help` 與 defaults 必須一致。
- 任何 ACID/WAL 變更：更新 `docs/ACID.md`，並補 crash/recovery test。
- 任何架構決策：新增 `docs/adr/NNNN-*.md`，不要只寫在 PR 描述。
