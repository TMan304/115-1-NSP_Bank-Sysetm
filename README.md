# NSP_Bank-Sysetm

---

## 團隊分工

| 成員 | 負責 |
| --- | --- |
| Sajuna | 協定與函式庫 |
| 王界誠 | 主機端 |
| Cyantus_LYX | 主機端 |
| easn | 客戶端與壓測 |

詳細分工範圍見 -> [CODEOWNERS](`CODEOWNERS`)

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
| [`docs/TEAM_GUIDE.md`](docs/TEAM_GUIDE.md) | 既有 | 開發規範 |
| `docs/protocl.md` | 待新增 | 溝通協議：封包定義及Server與Client的溝通定義 |
| `docs/BUILD.md` | 待新增 | 建置環境：詳細的編譯設定及如何使用啟動參數、環境變數的預設值及合法值 |

### 實作功能

| 功能 | 文件 | 作用 |
| --- | --- | --- |
| 1 | 2 | 3 |

### 決策與協作

| 文件 | 狀態 | 作用 |
| --- | --- | --- |
| [`docs/adr/`](docs/adr/) | 既有 | 關鍵決策與理由 |
| `CODEOWNERS` | 既有 | 目錄責任 |
| [`docs/agents/`](docs/agents/) | 既有 | agent 首要參考文件 |
| [`AGENTS.md`](AGENTS.md) | 既有 | agent 讀取入口 |
