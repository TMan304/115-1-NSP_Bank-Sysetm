# 開發環境與建置指南

本專案以 Docker 封裝完整的 Ubuntu 24.04 & C/C++ & GoogleTest 建置與執行環境（涵蓋 Server、Client 與 Benchmark）。容器階段與映像檔細節請直接參閱 [`docker/`](docker/) 與 [`.devcontainer/`](.devcontainer/)，本文件僅列出快速上手指令與參數規格。

## 快速指令（專案根目錄執行）

```bash
# 建置 Server 與 Client（預設 Release，會自動跑 GoogleTest）
docker compose -f docker/compose.yaml build

# 切換建置 Debug 版本（Linux / WSL2）
PRESET=debug docker compose -f docker/compose.yaml build
# Windows PowerShell：$env:PRESET="debug"; docker compose -f docker/compose.yaml build

# 啟動 / 關閉 Server 與 Client
docker compose -f docker/compose.yaml up
docker compose -f docker/compose.yaml down

# 執行 Benchmark 壓測（自動拉起 Server，測完移除 bench 容器）
docker compose -f docker/compose.yaml --profile bench run --rm bench

# 本機寫碼 + 容器增量編譯與測試（先建一次 dev 映像檔即可重複用）
docker build -f docker/Dockerfile --target dev -t myapp-dev .
docker run --rm -v "$(pwd):/workspace" myapp-dev \
  bash -c "cmake --preset debug && cmake --build --preset debug && ctest --preset debug --output-on-failure"


# cmake相關指令待定

```

> 若使用 VS Code，直接執行命令面板 **`Dev Containers: Reopen in Container`** 即可進入開發環境。
> 單獨建置特定階段可用 `docker build -f docker/Dockerfile --target <stage> .`（階段清單見 `docker/Dockerfile`）。

---

## 參數與環境變數

### 建置期（Build-time）

| 名稱 | 預設值 | 合法值 | 說明 |
| --- | --- | --- | --- |
| `PRESET` | `release` | `debug`, `release` | 切換最佳化＋strip（`release`）或保留除錯符號（`debug`） |
| `BUILD_JOBS` | `4` | 正整數（建議 `1`～`16`） | 平行編譯核心數；記憶體吃緊時可調降為 `2` |

### 執行期（Runtime）

> **TODO：** 實際 CLI 旗標與環境變數名稱待程式實作後對齊更新。

| 服務 | 用途 | 預設值 | 合法值 |
| --- | --- | --- | --- |
| `server` | 監聽埠號（Port） | `8080` | `1024`～`65535`（非 root 執行） |
| `client` | 連線目標位址 | `server:8080` | 主機名稱或 IP ＋ Port |
| `bench` | 模擬並行 Client 數 | `100` | 正整數 |

---

## CMake 建置設定

> **TODO：** 待 `CMakeLists.txt` 與 `CMakePresets.json` 定案後補充。

---

## 常見排查

* **建置被中斷（Exit Code 137 / OOM）**：調低 `BUILD_JOBS`（例如 `BUILD_JOBS=2`）。
* **Linux 掛載編譯後 `build/` 無法刪除**：`docker run` 補上 `--user $(id -u):$(id -g)` 對齊本機 UID。
* **Benchmark 偶發 `Connection refused**`：Server 尚未 listen 完成，先 `up -d server` 等就緒再跑 `bench`。
