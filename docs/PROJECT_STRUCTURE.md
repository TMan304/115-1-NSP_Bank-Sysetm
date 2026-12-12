# 專案結構

本文說明 repository 的目標結構（含已建立與待建立項目）：每個目錄/檔案放什麼、對應哪個 CMake target、依賴方向，以及新程式應該放哪裡。執行時行為見 `docs/ARCHITECTURE.md`；文件清單與狀態見 `README.md` 的「資料索引」。

## 目錄樹

```text
repo/
├── CMakeLists.txt
├── CMakePresets.json
├── .clang-format
├── .clang-tidy
├── .editorconfig
├── .dockerignore
├── .gitignore
├── README.md
├── AGENTS.md
├── CONTRIBUTING.md
├── CODEOWNERS
├── cmake/
│   ├── CompilerWarnings.cmake
│   ├── Sanitizers.cmake
│   └── Dependencies.cmake
├── libs/
│   ├── base/
│   │   ├── include/bank/base/
│   │   ├── src/
│   │   └── CMakeLists.txt
│   ├── net/
│   │   ├── include/bank/net/
│   │   ├── src/
│   │   └── CMakeLists.txt
│   ├── protocol/
│   │   ├── include/bank/protocol/
│   │   ├── src/
│   │   └── CMakeLists.txt
│   ├── ipc/
│   │   ├── include/bank/ipc/
│   │   ├── src/
│   │   └── CMakeLists.txt
│   ├── storage/
│   │   ├── include/bank/storage/
│   │   ├── src/
│   │   └── CMakeLists.txt
│   └── domain/
│       ├── include/bank/domain/
│       ├── src/
│       └── CMakeLists.txt
├── apps/
│   ├── server/
│   │   ├── src/
│   │   └── CMakeLists.txt
│   ├── client/
│   │   ├── src/
│   │   └── CMakeLists.txt
│   └── benchmark/
│       ├── src/
│       └── CMakeLists.txt
├── tests/
│   ├── unit/
│   ├── integration/
│   ├── stress/
│   ├── support/
│   └── CMakeLists.txt
├── benchmarks/
├── scripts/
├── docker/
│   ├── Dockerfile
│   ├── compose.yaml
│   └── .env.example
├── .github/workflows/ci.yml
└── docs/
    ├── REQUIREMENTS.md
    ├── SPEC.md
    ├── GLOSSARY.md
    ├── PROJECT_STRUCTURE.md
    ├── ARCHITECTURE.md
    ├── PROTOCOL.md
    ├── CONFIGURATION.md
    ├── ACID.md
    ├── BUILD.md
    ├── TESTING.md
    ├── DEPLOYMENT.md
    ├── DEMO.md
    ├── TEAM_GUIDE.md
    ├── adr/
    │   └── 0001-fail-stop-recovery.md
    └── agents/
        ├── domain.md
        ├── issue-tracker.md
        └── triage-labels.md
```

## 依賴方向

```text
bank_base
  ↑
  ├── bank_net
  ├── bank_protocol
  ├── bank_ipc
  ├── bank_storage
  └── bank_domain

bank_net + bank_protocol + bank_ipc + bank_storage + bank_domain
  ↑
bank-server

bank_net + bank_protocol
  ↑
bank-client / bank-benchmark
```

規則：

- 依賴只能由上往下，不能有 cycle。
- `libs/*` 不得依賴 `apps/*`。
- `protocol` 是純 codec，不碰 socket、process、檔案。
- `net` 不包含銀行業務知識。
- `domain` 只放純邏輯，不直接做 socket、file、process I/O；transaction coordinator 由 `apps/server` 組合 `ipc` + `storage` + `domain`。
- `storage` 只處理通用 WAL/snapshot/檔案，不懂帳戶語意。
- `ipc` 只處理 shared memory 與 process 同步，不懂帳戶語意。
- `base` 不得放業務邏輯，也不得成為新的 `common` 雜物間。

## 新程式放哪裡

| 要加的東西 | 放哪裡 | 必須同步 |
| --- | --- | --- |
| 新 wire message / 欄位 | `libs/protocol` | `docs/PROTOCOL.md`、protocol version、tests |
| 新 runtime 設定 | `libs/base` 的 configuration + app configuration | `docs/CONFIGURATION.md`、`--help`、tests |
| 新交易類型 / 不變量 | `libs/domain` | `docs/ACID.md`、tests |
| 新持久化格式 / recovery 步驟 | `libs/storage` | `docs/ACID.md`、crash tests |
| 新 socket / event loop 行為 | `libs/net` 或 `apps/server` | `docs/ARCHITECTURE.md`、integration tests |
| 新 CLI 參數 | `apps/*` | `docs/CONFIGURATION.md` |
| 新架構決策 | — | `docs/adr/NNNN-*.md` |

## Build 產物

```text
build/<preset>/
├── bin/
│   ├── bank-server
│   ├── bank-client
│   └── bank-benchmark
├── lib/
└── tests/
```

`build/` 不進版控；Docker build 也在 build stage 產生，不 copy 回 source tree。
