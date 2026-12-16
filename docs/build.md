# 開發環境與建置指南

可以直接在 Linux 上建置，或使用 Docker。程式使用 `signalfd`、`accept4`、`prctl` 等 Linux 專有功能，因此不支援 macOS 與 Windows 原生環境（可使用 WSL2 或 Docker）。

## 在 Linux 上建置

需要 GCC（支援 C++17）、CMake 3.25+、Ninja 與 GoogleTest。Ubuntu 24.04：

```bash
sudo apt-get install build-essential cmake ninja-build libgtest-dev
```

建置並測試：

```bash
cmake --preset debug && cmake --build --preset debug && ctest --preset debug
```

執行檔位於 `build/<preset>/bin/`。

| Preset | 用途 |
| --- | --- |
| `debug` | 日常開發 |
| `release` | 最佳化，用於壓測與部署 |
| `asan` | AddressSanitizer + UndefinedBehaviorSanitizer |
| `tsan` | ThreadSanitizer |

測試的分類與撰寫方式見 [TESTING.md](TESTING.md)。

## 使用 Docker

映像檔的各個階段見 [`docker/Dockerfile`](../docker/Dockerfile)。建置映像檔時會執行全部測試，失敗就不會產生映像檔。以下指令都在專案根目錄執行。

建置（預設 Release）：

```bash
docker compose -f docker/compose.yaml build
```

啟動 server 與 client：

```bash
docker compose -f docker/compose.yaml up -d
```

執行單一指令：

```bash
docker compose -f docker/compose.yaml run --rm client deposit 500 payroll
```

進入互動模式：

```bash
docker compose -f docker/compose.yaml run --rm client shell
```

執行壓測：

```bash
docker compose -f docker/compose.yaml --profile bench run --rm bench
```

停止。WAL 與 snapshot 存放在 `bank-data` volume，不會被刪除：

```bash
docker compose -f docker/compose.yaml down
```

停止並**永久刪除所有帳務資料**：

```bash
docker compose -f docker/compose.yaml down --volumes
```

切換為 Debug 版本：在指令前加上 `PRESET=debug`（PowerShell 為 `$env:PRESET="debug"`）。其他可用的環境變數見 [CONFIGURATION.md](CONFIGURATION.md#docker-compose)。

### 在容器中開發

VS Code 可執行 **`Dev Containers: Reopen in Container`**。或手動使用 dev 映像檔：

```bash
docker build -f docker/Dockerfile --target dev -t bank-dev .
```

```bash
docker run --rm -v "$(pwd):/workspace" bank-dev bash -c "cmake --preset debug && cmake --build --preset debug && ctest --preset debug"
```

## 常見問題

| 現象 | 處理方式 |
| --- | --- |
| 建置中斷，exit code 137 | 記憶體不足，設定 `BUILD_JOBS=2` |
| 切換本機與容器建置後，CMake 回報路徑不符 | 刪除 `build/` 後重新建置 |
| 容器產生的 `build/` 無法刪除 | `docker run` 加上 `--user $(id -u):$(id -g)` |
| `data directory ... is used by another server` | 同一個資料目錄已有 server 在執行 |
| `listen on ...: Address already in use` | 改用其他 `--port`，或停止占用該埠號的程式 |
| `allocate shared memory` 失敗 | `/dev/shm` 空間不足（約需 16 MB），Docker 可用 `--shm-size` 加大 |
| `AUTH_FAILED` | 帳號須在 1 ~ `--accounts` 之間，且兩端的 `--pin` 相同 |
| `INVALID_FRAME`，或登入後立即斷線 | 兩端的 `--xor-key` 必須相同 |
| 寫入交易很慢 | 受限於磁碟 `fdatasync`，見 [BENCHMARK.md](BENCHMARK.md) |
