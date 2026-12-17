# 報告分工與口試準備

整場 8 分鐘，四人各 2 分鐘。每個人負責的檔案、講稿與可能被問的問題都在自己的章節；[共同題](#共同題每個人都要會)則每個人都要會。

名詞定義見 [GLOSSARY.md](GLOSSARY.md)，逐檔導讀見 [CODE_GUIDE.md](CODE_GUIDE.md)。下文以函式名稱指出位置，不寫行號，因為行號會隨修改改變。

## 時間表

| 時間 | 講者 | 投影片 | 主題 |
| --- | --- | --- | --- |
| 0:00 – 2:00 | A Sajuna | 1 – 4 | 專案目標、協定設計 |
| 2:00 – 4:00 | B TMan | 5 – 6 | 系統架構、當機復原 |
| 4:00 – 6:00 | C easn | 7 – 8 | Worker 與 IPC、ACID 交易 |
| 6:00 – 8:00 | D Cyantus_LYX | 9 – 12 | Client、測試成果、Demo、總結 |

講稿為英文，與四人版簡報（Bank-System (8 min, 4 presenters)）每頁的講者備註相同。每人 237 到 255 個英文單字，以每分鐘 130 字計算為 109 到 118 秒，留有換人的時間。請各自計時練習；修改講稿時，兩邊要一起改。

## 報告規定與繳交清單

每組 8 分鐘，全程英文。老師會依簡報上的分工點名提問，只問各自負責的部分。

- [ ] 當天課堂先填寫專題題目
- [ ] 繳交最終簡報檔
- [ ] 繳交 GitHub 專案，確認 `main` 是最終版本
- [x] 簡報首頁列出所有組員姓名（投影片 1）
- [x] 簡報列出每個人的分工（投影片 2）
- [ ] 錄製 Demo 影片，放進投影片 11
- [ ] 依 [EVIDENCE.md](EVIDENCE.md) 的截圖清單補上畫面截圖
- [ ] 四人一起計時排練，包含換人與播放影片

### 錄製 Demo 影片

由 D 負責。使用儀表板，一個畫面就能看到 100 條連線、`kill -9`、復原時間與最後的餘額檢查：

```bash
scripts/dashboard.py --seconds 25 --kill-every 5
```

1. 終端機設為 110 × 40 以上、字體放大，錄製 16:9 的畫面。
2. 錄到最後出現 `PASSED` 為止，再剪成約 25 秒，不需要聲音。
3. 放進投影片 11，報告時一邊播放一邊念該頁講稿。
4. 在報告用的電腦上試播一次，並另存一份影片檔，以防簡報無法播放。

每次執行的請求數都不同，影片的數字不會等於簡報中的 13,652,429；後者來自 [BENCHMARK.md](BENCHMARK.md) 記錄的 30 秒測試。

## 如何準備

1. 讀自己的檔案，依表格順序，從上到下。
2. 不看答案回答自己的問題；答不出來就回到該函式。
3. 能在編輯器中**立刻打開**問題對應的函式，並逐行說明。
4. 至少完成一項「動手確認」：改一行，預測哪個測試會失敗，再執行驗證。
5. 兩兩互問：A 與 C 一組，B 與 D 一組，再交換。

「動手確認」括號中的結果都實際執行過。改完記得還原：`git checkout -- 檔案`。

執行特定測試的方式：

```bash
cmake --build --preset debug && ctest --preset debug -R FrameTest
```

不會的問題就說「這部分由某某負責，我知道的是……」，不要猜。

---

## A：協定與共用函式庫（Sajuna）

一句話：**把 TCP 的 byte stream 變成可靠、可驗證的訊息。**

### 負責檔案

`libs/` 下約 1,550 行，建置成 `libbank_common.so`。建議閱讀順序如下：

| 檔案 | 行數 | 內容 | 一定要能說明 |
| --- | ---: | --- | --- |
| `common/bytes.h` | 100 | `ByteWriter`、`ByteReader` | 為什麼逐 byte 位移，而不是直接 `memcpy` struct |
| `common/crc32.h`、`.cc` | 52 | CRC32 | `BuildTable` 在編譯期建表；`previous` 參數讓計算可以分段 |
| `protocol/frame.h`、`.cc` | 165 | Header、XOR、切 frame | `EncodeFrame`、`FrameDecoder::Next` 的檢查順序 |
| `protocol/messages.h`、`.cc` | 348 | 13 種 opcode 的 body | `EncodeMessage`、`DecodeMessage` 兩個 template |
| `net/socket.h`、`.cc` | 224 | Listen、connect、accept、單次讀寫 | `ConnectTo`、`FromReturnValue`、`WaitFor` |
| `net/frame_stream.h`、`.cc` | 85 | 會等待的收送，只給 client 用 | 為什麼 server 不可使用 |
| `common/result.h`、`error.h`、`.cc` | 141 | `Result<T>` 與錯誤碼 | 1000 以上的錯誤碼不會送上網路 |
| `common/log.h`、`.cc` | 119 | 日誌 | 一行只呼叫一次 `write` |
| `common/types.h`、`.cc` | 118 | 金額、交易型別、資金來源 | 金額為什麼用整數 |
| `common/option_parser.h`、`.cc` | 154 | 命令列與環境變數 | 命令列優先於環境變數 |
| `common/unique_fd.h` | 45 | File descriptor 的 RAII | 為什麼可以 move、不可以 copy |

測試：`tests/unit/` 的 `common_test.cc`、`frame_test.cc`、`messages_test.cc`，以及 `tests/integration/protocol_test.cc`。

文件：[protocol.md](protocol.md)、[ARCHITECTURE.md](ARCHITECTURE.md) 第 9 節。

### 講稿（投影片 1 – 4，約 255 字）

**投影片 1 封面**

> Good afternoon, everyone. Our project is Bank-System, a high-concurrency banking service written in C++17 on raw TCP sockets.

**投影片 2 分工**

> We split the work by module. I am Sajuna, and I am responsible for the protocol and the shared library. TMan is responsible for the Master process and recovery. easn is responsible for the Worker processes and transactions. Cyantus is responsible for the client and stress testing.

**投影片 3 目標**

> Our goals are simple to say but hard to achieve. Hundreds of users may deposit, withdraw, and transfer at the same time, and the balances must always be correct. If a process crashes at any moment, no money may be lost, and nobody may be charged twice.

**投影片 4 協定**

> Let me start with the protocol. TCP is a byte stream. One read may return half a message, or several messages together. So every message starts with a 16-byte header. It contains a magic number, the total length, an operation code, flags, and a CRC32 checksum.
>
> The receiver checks the magic number and the length as soon as the header arrives, so a fake length cannot waste our memory. When the whole message is here, it checks the CRC. In our tests we flip every single bit of a message, and every flip is detected.
>
> We also obfuscate the body with XOR. This is not encryption. A real bank should use TLS.
>
> All of this is compiled into one shared library. The server and the client use the same code, so they always agree on the format. Next, TMan will explain the server.

### 可能的問題

**為什麼需要 header 中的長度？收到一次 `recv` 不就是一個封包嗎？**
不是。TCP 是 byte stream，`recv` 的次數和對方 `send` 的次數沒有對應關係。`FrameDecoder` 以 `Append` 累積資料，`Next` 依長度切出 frame。`FrameTest.ReassemblesByteByByte` 和 `SplitsCoalescedFrames` 分別測試切碎與黏在一起的情況。

**`FrameDecoder::Next` 依什麼順序檢查？為什麼？**
Magic、長度、flags，然後才等 body 收齊、檢查 CRC。前三項只需要 header，可以提早拒絕；CRC 需要完整的 body。長度上限是 16 + 65,536 bytes，所以對方不能用一個很大的長度耗盡記憶體。

**CRC 計算哪些內容？先混淆還是先算 CRC？**
Header 的前 12 bytes 加上**實際傳輸的 body**，也就是先 XOR 再算 CRC。接收端因此先驗證 CRC，通過才還原，不會處理已經損毀的資料。Header 也在範圍內，所以操作碼或長度被改動也會被發現。

**CRC32 能防止有人竄改封包嗎？**
不能。CRC 沒有密鑰，攻擊者改完內容可以重算。它只能偵測傳輸錯誤。要防竄改需要 HMAC 或 TLS。

**TCP 本身就有 checksum，為什麼還要 CRC32？**
TCP 的 checksum 只有 16 bits，強度較弱，而且只保護傳輸過程。CRC32 在應用層再驗證一次，也能抓出程式自己組錯封包的情況。

**XOR 安全嗎？為什麼不直接用 AES？**
不安全。Key 只有 1 byte，最多試 255 次就能解開。我們只用它避免明文直接出現在封包中，文件也寫明不是加密。真正的保密應該用 TLS，這在 [SPEC.md](SPEC.md) 中列為不做的範圍。`ApplyXor` 會加入隨位置變化的 pad，所以連續相同的 byte 混淆後不會相同。

**為什麼用 big-endian？不同 CPU 會有問題嗎？**
網路慣例使用 big-endian。`ByteWriter` 和 `ByteReader` 用位移逐 byte 處理，結果與 CPU 的位元組順序無關，也不受 struct padding 影響，所以不需要 `htonl`。

**對方送來的 body 太短會怎樣？**
`ByteReader` 讀取超出範圍時回傳 0，並把 `ok()` 變成 `false`，不會存取非法記憶體。`DecodeMessage` 最後用 `Finished()` 檢查一次，太短或有多餘資料都回傳 `kMalformedBody`。

**`ConnectTo` 為什麼在 `poll` 之後還要檢查 `SO_ERROR`？**
Nonblocking `connect` 會先回傳 `EINPROGRESS`。Socket 變成可寫入只代表「有結果了」，失敗時同樣可寫入，所以要用 `SO_ERROR` 取得真正的結果。

**`MSG_NOSIGNAL`、`TCP_NODELAY`、`SO_REUSEADDR` 各做什麼？**
對方已關閉連線時，`send` 回傳錯誤而不是發出 `SIGPIPE` 終止行程；關閉 Nagle 演算法，小封包不延後送出；server 重新啟動時不必等待 `TIME_WAIT` 結束。

**`EAGAIN` 和 `recv` 回傳 0 有什麼不同？**
`EAGAIN` 是目前沒有資料，連線仍然正常；回傳 0 是對方已經關閉。`FromReturnValue` 分別轉成 `kWouldBlock` 與 `kClosed`。

**為什麼用 `Result<T>`，不用 exception？**
網路與磁碟錯誤是正常流程的一部分，寫在回傳型別上，呼叫端看得到。加上 `[[nodiscard]]` 和 `-Werror`，忘記處理回傳值會編譯失敗。

**多個 process 同時寫日誌，內容會交錯嗎？**
輸出到 pipe 時不會。每行先在 stack 上組好，最多 1,024 bytes，小於 Linux 的 `PIPE_BUF`（4,096），再用一次 `write` 送出，kernel 保證不交錯。也因為沒有使用 lock，fork 之後不會 deadlock。

### 動手確認

- 把 `kCrcCoveredHeaderBytes` 改成 8，預測哪個測試會失敗。（`DetectsEverySingleBitFlip`：操作碼與 flags 不再受保護。）
- 刪除 `Next` 中的長度檢查，執行 `FrameTest`。（`RejectsOversizedLengthFromHeaderAlone` 失敗，`DetectsEverySingleBitFlip` 直接 segmentation fault：長度小於 header 時，相減會 underflow。）

---

## B：Master process、復原與整合（TMan）

一句話：**管理所有行程的生命週期，當機後把資料還原到正確的狀態。**

### 負責檔案

程式約 1,140 行，另有建置與部署設定約 550 行。

| 檔案 | 行數 | 內容 | 一定要能說明 |
| --- | ---: | --- | --- |
| `apps/server/main.cc` | 21 | 程式進入點 | 解析設定後交給 `Master::Run` |
| `apps/server/master.h`、`.cc` | 304 | Prefork、信號、復原、關閉 | `Start` 的步驟順序、`RecoverFromCrash`、`Shutdown` |
| `apps/server/server_config.h`、`.cc` | 150 | 所有參數與合法範圍 | 預設 4 個 worker、閒置逾時 30 秒 |
| `libs/ledger/wal.h`、`.cc` | 167 | 每筆 64 bytes 的交易日誌 | `ReadAll` 如何判斷 torn tail、`Sync` |
| `libs/ledger/snapshot.h`、`.cc` | 192 | 完整帳本狀態檔 | `SaveSnapshot` 的四個步驟 |
| `libs/ledger/storage.h`、`.cc` | 161 | 組合 WAL 與 snapshot | `Recover`、`Replay`、`Checkpoint` |
| `libs/ledger/file_util.h`、`.cc` | 76 | 完整讀寫檔案、同步目錄 | `WriteFully` 為什麼需要迴圈 |
| `libs/ledger/failpoint.h`、`.cc` | 64 | 測試用：在指定步驟 `kill -9` 自己 | 四個時間點 |
| `CMakeLists.txt`（根目錄、`libs/`、`apps/`、`tests/`）、`CMakePresets.json`、`cmake/CompilerOptions.cmake` | 253 | 建置系統 | 哪個是 `.so`、哪個是 `.a`、`$ORIGIN` |
| `docker/Dockerfile`、`Dockerfile.dockerignore`、`compose.yaml`、`.devcontainer/` | 241 | 容器 | Multi-stage；測試沒過就不會產生映像檔 |
| `scripts/demo.sh` | 60 | 可靠性示範 | 能現場執行 |

測試：`tests/unit/storage_test.cc`，`tests/integration/` 的 `crash_recovery_test.cc`、`lifecycle_test.cc`。

文件：[ARCHITECTURE.md](ARCHITECTURE.md) 第 1、2、3、6 節、[ADR-0001](adr/0001-fail-stop-recovery.md)、[build.md](build.md)、[CONFIGURATION.md](CONFIGURATION.md)。

### 講稿（投影片 5 – 6，約 235 字）

**投影片 5 架構**

> Thank you. I am responsible for the Master process, recovery, and integration.
>
> The server has one Master process and four Worker processes by default. The Master prepares everything first. It locks the data directory, creates the shared memory, recovers the ledger into it, and opens the listening socket. Only then does it fork the Workers, so they all inherit the same resources.
>
> The Master never handles a transaction. It only supervises, because a simple process is less likely to fail. We also do not use signal handlers for control. Signals are blocked before the fork, and the main loop takes them one by one.

**投影片 6 當機復原**

> Now, recovery. Every transaction is written to the write-ahead log and synced to disk before the ledger changes. After every one hundred thousand transactions, we save a full snapshot and clear the log.
>
> If a Worker dies, the shared memory may be half updated. We do not try to repair it. The Master stops all Workers, loads the snapshot, replays the log, and starts new Workers. In our test this took only 7 to 17 milliseconds. The listening socket stays open, so new clients wait instead of being refused.
>
> We tested this by killing a Worker at four points: before the log write, after the sync, between the debit and the credit, and before the reply. In all four cases, the transfer happened exactly once. Next, easn will explain how a Worker handles a transaction.

### 可能的問題

**什麼是 prefork？為什麼不是每條連線 fork 一次？**
啟動時就先 fork 固定數量的 worker，每個 worker 處理很多條連線。每條連線 fork 一次，會有建立行程的成本，一千條連線就有一千個行程。

**`Start` 中各步驟的順序可以交換嗎？**
不行。信號要在 fork 之前封鎖，worker 才會繼承，也不會漏掉 `SIGCHLD`。Shared memory 和 listener 要在 fork 之前建立，worker 才能繼承同一份。復原要在 listen 之前完成，client 才不會連上尚未就緒的 server。

**使用者按 Ctrl-C 時，哪些行程會收到 `SIGINT`？**
前景 process group 中的所有行程都會收到。Worker 繼承了封鎖設定，所以不受影響；master 以 `sigwaitinfo` 取出後進入 `Shutdown`，再送 `SIGTERM` 給每個 worker。

**為什麼要 `waitpid`？為什麼用迴圈？**
不回收的話，結束的 child 會變成 zombie process。多個 `SIGCHLD` 可能合併成一個，所以 `ReapWorkers` 用 `WNOHANG` 一直回收到沒有為止。

**只死了一個 worker，為什麼要全部重啟？**
它可能死在交易途中，shared memory 只更新了一半。統一重建，復原路徑就只有一條，容易驗證。代價是短暫中斷。決策記錄在 [ADR-0001](adr/0001-fail-stop-recovery.md)，其中也寫了沒有採用的方案。

**用 `SIGKILL` 終止其他 worker，不會遺失交易嗎？**
不會。已經回覆的交易都在 WAL 中；進行到一半的交易，WAL 完整就會重放，不完整就忽略，再由 client 重送。

**WAL 最後一筆只寫了一半會怎樣？**
每筆 record 固定 64 bytes，最後 4 bytes 是 CRC32。`ReadAll` 發現最後一筆不完整時忽略它，因為它還沒有同步完成，一定沒有回覆過 client。損毀若在中間，代表不是單純的中斷，所以拒絕啟動。

**最後一筆已經回覆過，之後才因磁碟故障損毀呢？**
目前無法分辨，會被當成 torn tail 忽略，這筆交易就會遺失。這是已知的限制：WAL 防的是當機，不是儲存媒體損壞。防後者需要複本或 RAID。

**為什麼是 `fdatasync`，不是 `fsync`？只呼叫 `write` 不行嗎？**
`write` 只寫到 page cache，斷電就會遺失。`fdatasync` 會把資料與讀取所需的 metadata（例如檔案長度）寫入磁碟，但省略修改時間之類的資訊，成本較低。

**`SaveSnapshot` 為什麼不直接覆寫舊檔？**
寫到一半當機，新舊兩份就都沒有了。所以先寫暫存檔、`fsync`、`rename`，最後同步目錄。`rename` 是 atomic，任何時間點磁碟上都有一份完整的 snapshot。同步目錄是為了讓改名這件事也落到磁碟。

**Snapshot 寫完、WAL 還沒清空就當機，交易會重複執行嗎？**
不會。`Replay` 會略過 txid 小於等於 `last_txid` 的交易。測試是 `SkipsTransactionsAlreadyInSnapshot`。

**Master 自己死了怎麼辦？**
Worker 設定了 `PR_SET_PDEATHSIG`，kernel 會一併終止它們。之後由 Docker 的 restart policy 重新啟動，再走一次復原流程。

**Worker 一啟動就當機，會無限重啟嗎？**
不會。10 秒內超過 5 次就放棄，以 exit code 1 結束，見 `CrashingTooOften`。

**同時啟動兩個 server 使用同一個資料目錄呢？**
第二個會失敗。`LockDirectory` 使用 `flock`，重試 3 秒仍拿不到就回報錯誤。這個 lock 由 worker 透過 fork 共同持有，全部結束才會釋放。

**正常關閉時，何時不寫最後的 snapshot？**
有 worker 不正常結束，或等待逾時被強制終止時。此時 shared memory 不可信，改由下次啟動時重放 WAL。

**為什麼 common 是 `.so`，ledger 是 `.a`？執行檔如何找到 `.so`？**
Common 由 server、client、壓測工具共用，所以用動態函式庫；ledger 只有 server 使用。RPATH 設為 `$ORIGIN/../lib`，也就是相對於執行檔的位置，搬動整個目錄仍然可以執行。可以用 `ldd` 現場展示。

### 動手確認

- 把 `Replay` 中略過舊 txid 的那一行刪除，執行 `StorageTest`。（`SkipsTransactionsAlreadyInSnapshot` 失敗。）
- 以 `--failpoint mid_apply` 啟動 server，轉帳一次，對照日誌說明每一行。

---

## C：Worker process 與 IPC（easn）

一句話：**多個行程同時處理請求，但每筆交易都像單獨執行一樣正確。**

### 負責檔案

約 1,250 行。

| 檔案 | 行數 | 內容 | 一定要能說明 |
| --- | ---: | --- | --- |
| `apps/server/worker.h`、`.cc` | 183 | Event loop | `Run` 中 `entries` 的順序、`AcceptOne` |
| `apps/server/connection.h`、`.cc` | 226 | 單一連線的緩衝區、逾時、backpressure | `OnReady`、`CheckTimeouts`、`BeginDrain` |
| `apps/server/request_handler.h`、`.cc` | 222 | Frame 進、frame 出 | `Handle`、`HandleLogin`、`RunTransaction` |
| `libs/ledger/shared_region.h`、`.cc` | 173 | Shared memory 與 mutex | `Create`、`InitializeMutex`、`LedgerLock` |
| `libs/ledger/transaction_engine.h`、`.cc` | 151 | 執行交易的唯一入口 | `Execute` 的四個步驟 |
| `libs/ledger/ledger.h`、`.cc` | 308 | 驗證、套用、去重 | `ValidateTransaction`、`ApplyTransaction`、`LookupRequest` |

測試：`tests/unit/` 的 `connection_test.cc`、`request_handler_test.cc`、`ledger_test.cc`、`transaction_engine_test.cc`。

文件：[ARCHITECTURE.md](ARCHITECTURE.md) 第 4、5、7 節。

### 講稿（投影片 7 – 8，約 240 字）

**投影片 7 Worker 與 IPC**

> Thank you. I am responsible for the Worker processes and IPC.
>
> Each Worker is a single-threaded event loop. It uses poll to wait for many connections at once. Every socket is non-blocking, so one slow client cannot stop the others. Clients that never log in, send half a message, or never read our replies are closed by a timeout.
>
> All Workers share one ledger in shared memory, protected by one mutex that works across processes. The mutex is robust. If its owner dies, the next Worker is told, instead of waiting forever. That Worker does not continue. It stops at once, and the recovery you just heard about begins.

**投影片 8 ACID**

> Inside the lock, a transfer has four steps. First, we check whether this request was already executed. If so, we return the old result. Second, we validate the accounts and the balance. Third, we write one record to the log and sync it. Fourth, we apply the debit and the credit. Only after that do we reply.
>
> This gives us ACID. One transfer is one log record, so it is all or nothing. We validate before writing, so the ledger stays consistent. One lock runs one transaction at a time, so they are isolated. And we sync before replying, so the result is durable.
>
> In our test, six processes run 1,800 transactions at the same time, and the total is exactly right. Next, Cyantus will present the client and our test results.

### 可能的問題

**`MAP_SHARED` 和 `PTHREAD_PROCESS_SHARED` 有什麼不同？**
`MAP_SHARED` 讓多個行程看到同一塊實體記憶體。`PTHREAD_PROCESS_SHARED` 讓放在裡面的 mutex 可以跨行程使用。兩個都需要，少了後者屬於未定義行為。

**Robust mutex 解決什麼問題？**
持有者被 `kill -9` 時不會解鎖，其他行程會永遠等待。設定 robust 後，下一個取得者會收到 `EOWNERDEAD`。

**收到 `EOWNERDEAD` 後，為什麼不呼叫 `pthread_mutex_consistent` 繼續執行？**
因為帳本可能只扣款還沒入帳。我們直接解鎖並 `FailStop`，mutex 從此失效，其他等待者收到 `ENOTRECOVERABLE`，同樣結束，再由 master 重建。測試是 `FailsStopWhenLockOwnerDied`。

**餘額檢查為什麼一定要在鎖裡面？**
在外面檢查，兩個 worker 可能同時看到餘額 100，各自扣 100，結果變成負數。檢查與扣款必須是同一個不可分割的區段。

**整本帳用一個鎖，不會很慢嗎？**
會限制寫入速度，這是刻意的取捨：正確性容易證明，也不會 deadlock。實際瓶頸是 `fdatasync`，NVMe 上每秒約兩千筆。改進方向是 group commit，也就是多筆交易共用一次同步。單純改成每個帳戶一個鎖幫助有限，因為仍然要寫入同一份 WAL。

**查詢餘額也要拿鎖嗎？**
要。否則可能讀到轉帳做到一半的狀態，而且同時讀寫同一個變數屬於 data race。

**步驟 3 失敗會怎樣？**
分兩種。`Write` 失敗時交易沒有發生，回傳 `kStorageFailure`；`wal_bytes` 沒有前進，下一筆會覆蓋它。`Sync` 失敗時無法知道資料有沒有落到磁碟，不能回答成功或失敗，所以 `FailStop`，由復原流程重新讀檔決定。

**如何判斷請求是重送的？**
每個 `client_id` 記住最近一筆成功的交易。`request_id` 相同且內容相同，就回傳先前的結果；內容不同是 `REQUEST_CONFLICT`；比較舊是 `STALE_REQUEST`。只記一筆就夠，因為 client 一次只送一個請求，而且編號遞增。

**這張表會一直變大嗎？**
不會，固定 1024 × 16 格。同一組滿了就淘汰最久沒有交易的 client。被淘汰的 client 如果之後才重送，會被當成新請求，這是理論上的限制。

**被拒絕的交易會記錄 `request_id` 嗎？**
不會。被拒絕的交易不改變任何狀態，重送時會重新驗證一次，結果可能因為餘額改變而不同，但不會重複扣款。

**為什麼用 `poll`，不用 `epoll` 或多執行緒？**
100 條連線分給 4 個 worker，每個只有約 25 條，`poll` 的掃描成本很小，程式也比較簡單。連線數到數千條時才值得改用 `epoll`。

**四個 worker 同時等同一個 listener，來了一條連線會怎樣？**
閒置的 worker 可能都被喚醒，但只有一個 `accept4` 成功，其他得到 `EAGAIN`，視為正常。這叫 thundering herd，worker 數少時影響很小。每輪只接受一條，讓連線分散得比較平均。

**Client 只送請求、不收回應會怎樣？**
回應超過 256 KiB 就停止讀取與處理，這是 backpressure；持續 5 秒沒有進展就關閉連線。

**Worker 如何處理 `SIGTERM`？**
透過 `signalfd`，信號變成一個可以被 `poll` 監看的 file descriptor。收到後 `BeginDrain`：停止接受新連線、處理已經送達的請求、送完回應才關閉。

**Shared memory 為什麼建立後立刻 `shm_unlink`？**
Worker 靠 fork 繼承 mapping，不需要名稱。先移除名稱，即使所有行程都被 `kill -9`，kernel 也會自動回收。

**為什麼要 `posix_fallocate`？**
只用 `ftruncate` 不會真的配置空間，`/dev/shm` 不足時，會在存取途中收到 `SIGBUS`。先配置就能在啟動時回報錯誤。

**PIN 比對為什麼不用 `==`？**
`==` 遇到第一個不同的字元就結束，可以從回應時間逐字猜測。`ConstantTimeEquals` 的時間與相符的字元數無關，但長度不同時會提早結束，所以仍可能洩漏長度。

### 修正過的 bug：大量 pipelining 會停住

這是 C 的程式中真實發生過的問題，很適合用來說明 event loop。

2026-12-17 以 release 版實測：同一條連線一次送出 600 個稽核請求，修正前只收到 212 個回應就停住，修正後 600 個全部收到。

- **原因**：`ProcessFrames` 在待送資料達到 256 KiB 時暫停。若同一次 `OnReady` 的 `Flush` 隨即把資料全部送完，decoder 中剩下的完整請求就沒有任何事件會觸發處理：沒有待送資料，所以沒有 `POLLOUT`；client 也沒有再送資料，所以沒有 `POLLIN`。
- **影響**：只有不等回應就連續送出大量請求的 client。`BankClient` 一次只送一個請求，不會遇到；沒有處理的請求也不會被執行，帳務仍然正確。
- **修正**：`OnReady` 在 `Flush` 結束暫停後繼續處理，直到沒有完整的 frame，或資料真的送不出去。每次 `OnReady` 最多讀取 16 KiB，所以重複次數有上限，不會一直占用 event loop。
- **測試**：`ResumesWhenFlushEndsPause` 和 event loop 一樣，只在 `poll` 回報就緒時呼叫 `OnReady`。原有的 `PausesReadingWhilePeerDoesNotReceive` 只測對方不接收，所以沒有發現。

### 動手確認

- 在 `OnReady` 中把 `while (!finished_ && resumed)` 改成 `if`，執行 `ConnectionTest`。（`ResumesWhenFlushEndsPause` 失敗，只收到 212 個回應。）
- 把 `LedgerLock lock(data_)` 從 `Execute` 移除，執行 `TransactionEngineTest`。（`ConcurrentProcessesPreserveTotal` 與 `FailsStopWhenLockOwnerDied` 失敗。）
- 交換 `Execute` 中寫 WAL 與 `ApplyTransaction` 的順序，說明在中間當機會發生什麼事。

---

## D：Client 與壓測（Cyantus_LYX）

一句話：**斷線時安全重送，並用數據證明前三個人做的事是正確的。**

### 負責檔案

C++ 約 1,380 行，另有 script 約 1,060 行。

| 檔案 | 行數 | 內容 | 一定要能說明 |
| --- | ---: | --- | --- |
| `libs/client/bank_client.h`、`.cc` | 305 | 自動重連與重送 | `Call`、`IsFinalAnswer`、`WaitBeforeRetry` |
| `apps/client/main.cc`、`commands.h`、`.cc` | 302 | 指令列與互動模式 | `RunShell` 如何送出心跳、`LineReader` |
| `apps/benchmark/main.cc` | 96 | 壓測參數 | Exit code 代表是否通過 |
| `apps/benchmark/load_generator.h`、`.cc` | 348 | 多執行緒壓測 | `StartGate`、`LoadThread::RunOne`、`SumBalances` |
| `apps/benchmark/report.h`、`.cc` | 156 | 統計與輸出 | `PercentileMs` |
| `apps/benchmark/timeline.h`、`.cc` | 175 | 逐時統計 | `LiveProgress` 為什麼對齊 64 bytes |
| `scripts/benchmark.sh` | 67 | 測試多種 worker 數與 workload | 每組 worker 數使用全新的資料目錄 |
| `scripts/dashboard.py` | 516 | 即時儀表板，定期 `kill -9` | `kill_one_worker` 的限制 |
| `scripts/report.py`、`report_template.html` | 480 | 產生 HTML 圖表 | 資料如何嵌入範本 |

測試：`tests/integration/stress_test.cc`；`tests/support/` 的 `server_process`（啟動真正的 server）、`engine_fixture.h`、`temp_directory.h`、`transactions.h`。

文件：[BENCHMARK.md](BENCHMARK.md)、[ARCHITECTURE.md](ARCHITECTURE.md) 第 8 節、[EVIDENCE.md](EVIDENCE.md)。

### 講稿（投影片 9 – 12，約 240 字）

**投影片 9 服務與 client**

> Thank you. I am responsible for the client and stress testing.
>
> Users can log in, check the balance, deposit, withdraw, transfer, and see their last 32 changes with the source of the money.
>
> The hard part is a lost connection. After a timeout, the client cannot know whether the request was lost or only the reply was lost. So it reconnects and sends the same request ID again, and the server makes sure it runs only once.

**投影片 10 測試與成果**

> We wrote 71 automated tests, and we also run them with sanitizers to find memory errors and data races.
>
> For the stress test, one hundred threads open one hundred connections. With data in memory, we reach about 444 thousand requests per second. On a real SSD, it is about 4 thousand, because every transaction waits for the disk. That is the price of not losing data.

**投影片 11 Demo（播放影片）**

> This is a recording of a real run. One hundred clients are sending requests, and we kill a Worker every five seconds. Each time, the throughput dips only for a moment. The Master recovers, and the clients reconnect by themselves.
>
> In our thirty-second test, we completed more than 13 million requests with zero failures, and the total balance was correct.

**投影片 12 總結**

> To conclude: our system is correct, concurrent, and recovers from crashes. The disk sync limits our write speed, so our next step is group commit, which lets many transactions share one sync.
>
> Thank you for listening. We are happy to answer your questions.

### 可能的問題

**重送為什麼不會重複扣款？**
`Call` 在迴圈**外面**產生 `request_id`，所有嘗試共用同一個。Server 以 `(client_id, request_id)` 認出重送，直接回傳先前的結果。

**哪些錯誤會重試，哪些不會？**
見 `IsFinalAnswer`。斷線、逾時、I/O 錯誤與損毀的 frame 會重試，因為不知道結果。餘額不足、PIN 錯誤等 server 已明確回答，重送也不會改變，所以直接回傳。

**逾時後為什麼要丟棄連線？**
晚到的回應可能被誤認為下一個請求的回應。重新連線可以避免，另外 `Exchange` 也會比對回應中的 `request_id`。

**重新登入也會用掉 `request_id`，這樣重送的編號不是變舊了嗎？**
不會。Server 只記錄**成功交易**的編號，登入和查詢不記錄。重送的交易編號仍然大於或等於 server 記住的編號。

**隨機等待（jitter）有什麼用？**
Server 恢復時，一百個 client 若同時重連，會造成瞬間尖峰。隨機縮短至 50% 到 100%，可以把重連分散開來。

**為什麼需要 `StartGate`？**
沒有它，先啟動的執行緒會在其他連線建立之前就開始，並行數不到一百，連線時間也會混進結果。做法是 mutex 加兩個 condition variable，效果等同 barrier，但多了「有人連線失敗就取消」的功能。

**統計時為什麼不需要 lock？**
每個執行緒只寫自己的 `ThreadStats`，全部 `join` 之後主執行緒才合併。即時進度由另一個執行緒讀取，所以用 atomic；每個 `LiveProgress` 對齊 64 bytes，避免 false sharing。

**p99 是什麼？怎麼算？為什麼不只看平均？**
99% 的請求在這個時間內完成。`PercentileMs` 先排序，再取第 ⌈0.99 × n⌉ 個。平均會掩蓋少數很慢的請求，例如 NVMe 的平均是 25 ms，p99 卻是 119 ms。

**為什麼用 `steady_clock`？**
`system_clock` 可能因校時而跳動，算出錯誤甚至負的時間。`steady_clock` 只會往前。

**444,133 和 3,976 為什麼差一百倍？哪一個才是真正的成績？**
真正部署的成績是 NVMe 的 3,976。Tmpfs 在記憶體中，`fdatasync` 幾乎沒有成本，用來看程式本身的處理能力，但斷電後資料不會保留。報告中兩個都有標示。

**NVMe 上增加 worker，為什麼沒有變快？**
所有交易在同一個鎖裡逐筆等待 `fdatasync`，瓶頸在磁碟同步延遲，不在 CPU。單獨測試同一顆 SSD 附加 64 bytes 加同步，每秒約 1,600 到 2,300 次，與 `write` 的結果相當。

**這是 closed-loop 壓測，有什麼限制？**
每個 client 收到回應才送下一個。Server 變慢時請求也跟著變少，可能低估真實流量下的延遲。而且 client 與 server 在同一台機器，不包含真實網路的延遲，也會互相競爭 CPU。

**總金額正確就能證明沒有錯誤嗎？**
不能完全證明。它可以抓出轉帳只做一半、重複扣款等問題；但如果錯誤剛好不影響總和，例如轉給錯的帳戶，就抓不到。所以另外有 `FailpointTest` 檢查每個帳戶的餘額與紀錄筆數。

**失敗 0 個，代表沒有人遇到斷線嗎？**
不是。被 `kill` 時連線會中斷，client 自動重連並重送，最後都成功。重送次數會另外列在 `retries`。

**心跳怎麼運作？**
登入回應包含 server 的閒置逾時，client 以三分之一作為間隔。`RunShell` 用 `poll` 等待鍵盤輸入，時間到仍沒有輸入就送出心跳。不使用 `std::getline`，因為它會把後面幾行先讀進自己的 buffer，`poll` 就看不到了。

### 動手確認

- 把 `Call` 中產生 `request_id` 的那一行移進迴圈，執行 `FailpointTest`，觀察哪些時間點會重複扣款。（`after_fsync`、`mid_apply`、`before_ack`。）
- 執行 `scripts/dashboard.py --kill-every 0`，按 `k` 現場示範復原。

---

## 共同題：每個人都要會

**請說明一筆轉帳從按下 Enter 到看見結果的完整過程。**

| 步驟 | 位置 | 負責 |
| --- | --- | --- |
| 1. 解析指令 | `commands.cc` 的 `Transfer` | D |
| 2. 產生 `request_id`，必要時連線與登入 | `BankClient::Call` | D |
| 3. 編碼、混淆、計算 CRC | `EncodeMessage`、`EncodeFrame` | A |
| 4. `poll` 通知有資料 | `Worker::Run` | C |
| 5. 切出 frame、驗證 CRC | `FrameDecoder::Next` | A |
| 6. 檢查登入，轉成交易 | `RequestHandler::Handle` | C |
| 7. 取得鎖、去重、驗證 | `TransactionEngine::Execute` | C |
| 8. 寫入 WAL 並同步 | `Wal::Write`、`Wal::Sync` | B |
| 9. 扣款與入帳 | `ApplyTransaction` | C |
| 10. 送出回應 | `Connection::Flush` | C |
| 11. 比對 `request_id`，顯示結果 | `BankClient::Exchange`、`PrintTransaction` | D |

**在第 8 步和第 9 步之間 `kill -9` 會怎樣？**
WAL 已經完整，交易必定生效。Master 重建時重放這筆交易；client 斷線後重送相同的 `request_id`，得到先前的結果，不會再扣一次。

**使用了哪些 IPC？**
Shared memory 存放帳本與統計，process-shared mutex 負責同步，signal 用於關閉與通知 child 結束。Client 與 server 之間使用 TCP。

**為什麼用多行程，不用多執行緒？**
課程要求 Master-Worker。行程之間的記憶體隔離，一個 worker 當機不會直接破壞其他 worker 的私有記憶體，也可以被單獨偵測與重啟；代價是共享資料需要 shared memory 與跨行程的鎖。

**系統目前的限制是什麼？**
單機，沒有複本；XOR 不是加密，所有帳戶共用示範用的 PIN；寫入速度受每筆同步限制；復原時服務會短暫中斷。

**程式是你們自己寫的嗎？AI 幫了多少？**
誠實回答，並能解釋自己負責的每一個檔案。被要求現場修改時，先說明會影響哪些測試，再動手。
