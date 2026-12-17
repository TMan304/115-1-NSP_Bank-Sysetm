# 應用層協定

本協定直接建立在 TCP 上，不使用 HTTP 或 WebSocket。實作位於 [`libs/protocol/`](../libs/protocol/)。

## 1. Frame

所有多位元組整數一律使用 big-endian（network byte order）。

```text
 0               4               8       10      12              16
 +---------------+---------------+-------+-------+---------------+-----------+
 |     magic     | frame length  |opcode | flags |     CRC32     |   body    |
 +---------------+---------------+-------+-------+---------------+-----------+
```

| 位移 | 長度 | 欄位 | 說明 |
| ---: | ---: | --- | --- |
| 0 | 4 | magic | 固定為 `0x48435350`（ASCII `HCSP`） |
| 4 | 4 | frame length | 整個 frame 的長度，包含 16 bytes header |
| 8 | 2 | opcode | 見第 3 節 |
| 10 | 2 | flags | bit 0：body 經過 XOR 混淆；其餘位元保留，必須為 0 |
| 12 | 4 | CRC32 | header 前 12 bytes 加上實際傳輸的 body |
| 16 | 0 ~ 65536 | body | 依 opcode 而定 |

接收端依序檢查 magic、長度、flags、CRC32。任何一項失敗都代表無法再找到下一個 frame 的起點，因此 server 回傳 `INVALID_FRAME`（`request_id` 為 0）後關閉連線。

### XOR 混淆

設定 key（`--xor-key`，非 0）時，第 `i` 個 byte 與 `key ^ ((i * 31 + 17) & 0xFF)` 做 XOR。傳送端先混淆再計算 CRC32，接收端先驗證 CRC32 再還原。Client 與 server 必須使用相同的 key。這只是混淆，不是加密。

## 2. 連線流程

```mermaid
sequenceDiagram
  participant C as client
  participant S as server
  C->>S: TCP connect
  C->>S: LOGIN_REQ（client_id、account、PIN）
  S-->>C: LOGIN_RSP（idle timeout）
  loop 每個請求
    C->>S: request（request_id）
    S-->>C: response 或 ERR_RSP（相同 request_id）
  end
  loop 閒置時
    C->>S: HEARTBEAT_REQ
    S-->>C: HEARTBEAT_RSP
  end
  C->>S: 關閉連線
```

- 登入是第一個請求，其他請求在登入前一律得到 `NOT_LOGGED_IN`。
- 登入後只能操作該帳戶，因此請求中不含自己的帳號。
- Server 允許連續送出多個請求（pipelining），並依序回應。`BankClient` 則一次只送一個。

### Idempotency key

`client_id` 是 client 隨機產生的 64 位元整數，在登入時提供一次；`request_id` 由 client 遞增。兩者組成 idempotency key：

- 重送時必須使用相同的 `client_id`、`request_id` 與內容。
- 新的交易必須使用更大的 `request_id`。
- 只有儲值、提款、轉帳會檢查；查詢可以任意重送。

## 3. Opcode 與 body

型別：`u8`/`u16`/`u32`/`u64` 為無號整數，`i64` 為二補數有號整數，`string` 為 `u16` 長度加上內容。金額為最小貨幣單位的整數。

所有 body 的第一個欄位都是 `u64 request_id`，response 會帶回相同的值，下表省略不列。

| Opcode | 名稱 | 方向 | `request_id` 之後的欄位 |
| --- | --- | --- | --- |
| `0x0001` | LOGIN_REQ | C → S | `u64 client_id`、`u32 account`、`string pin` |
| `0x0002` | LOGIN_RSP | S → C | `u32 idle_timeout_ms` |
| `0x0010` | DEPOSIT_REQ | C → S | `i64 amount`、`u8 source` |
| `0x0011` | WITHDRAW_REQ | C → S | `i64 amount` |
| `0x0012` | BALANCE_REQ | C → S | 無 |
| `0x0013` | TX_RSP | S → C | `u64 txid`、`i64 balance` |
| `0x0014` | TRANSFER_REQ | C → S | `u32 to_account`、`i64 amount` |
| `0x0015` | BALANCE_RSP | S → C | `i64 balance` |
| `0x0016` | AUDIT_REQ | C → S | `u16 limit` |
| `0x0017` | AUDIT_RSP | S → C | `u16 count`、`count` 筆異動（由新到舊） |
| `0x0020` | HEARTBEAT_REQ | C → S | 無 |
| `0x0021` | HEARTBEAT_RSP | S → C | 無 |
| `0x00FF` | ERR_RSP | S → C | `u16 code`、`string message` |

Body 長度必須與欄位完全相符；不足或有多餘資料都回傳 `MALFORMED_BODY`，連線仍可繼續使用。

### 異動紀錄（稽核用，共 38 bytes）

| 長度 | 欄位 | 說明 |
| ---: | --- | --- |
| 8 | txid | 交易編號 |
| 8 | timestamp | Unix 毫秒 |
| 8 | delta | 正數為收入，負數為支出 |
| 8 | balance_after | 該筆交易後的餘額 |
| 4 | counterparty | 轉帳的對方帳戶；其他交易為 0 |
| 1 | type | 1 儲值、2 提款、3 轉帳 |
| 1 | source | 0 無（支出）、1 現金、2 薪資、3 他行匯入、4 行內轉帳 |

儲值請求只能使用 source 1 ~ 3。每個帳戶保留最近 32 筆。

## 4. 錯誤碼

| 代碼 | 名稱 | 說明 |
| ---: | --- | --- |
| 1 | INVALID_FRAME | Frame 損毀，連線隨後關閉 |
| 2 | UNKNOWN_OPCODE | 不支援的 opcode |
| 3 | MALFORMED_BODY | Body 與 opcode 不符 |
| 10 | NOT_LOGGED_IN | 尚未登入 |
| 11 | ALREADY_LOGGED_IN | 重複登入 |
| 12 | AUTH_FAILED | 帳戶或 PIN 錯誤，連線隨後關閉 |
| 20 | ACCOUNT_NOT_FOUND | 收款帳戶不存在 |
| 21 | INVALID_AMOUNT | 金額不是正數，或超過上限 |
| 22 | INSUFFICIENT_FUNDS | 餘額不足 |
| 23 | BALANCE_LIMIT_EXCEEDED | 交易後餘額會超過上限 |
| 24 | SAME_ACCOUNT | 轉帳給自己 |
| 25 | INVALID_FUND_SOURCE | 不允許的資金來源 |
| 30 | STALE_REQUEST | `request_id` 比已處理的更舊 |
| 31 | REQUEST_CONFLICT | `request_id` 相同但內容不同 |
| 40 | STORAGE_FAILURE | 無法寫入 WAL，交易沒有執行 |

收到 ERR_RSP 代表請求已有明確結果，不需要重送（`INVALID_FRAME` 例外）。連線中斷或逾時才需要重連並重送。

## 5. 新增一個 opcode

1. 在 [`frame.h`](../libs/protocol/frame.h) 的 `Opcode` 加入新數值；已使用的數值不可更改。
2. 在 [`messages.h`](../libs/protocol/messages.h) 與 `messages.cc` 定義 `Write` 與 `Read`，兩者的欄位順序必須相同。
3. 在 [`request_handler.cc`](../apps/server/request_handler.cc) 的 `Handle` 加入處理。
4. 在 [`bank_client.h`](../libs/client/bank_client.h) 加入對應的函式。
5. 在 `messages_test.cc` 加入 round-trip 測試，並更新本文件。
