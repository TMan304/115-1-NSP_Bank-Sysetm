# 安全性與可靠性：執行證明

以下為 [`scripts/demo.sh`](../scripts/demo.sh) 的實際輸出，可自行重現：

```bash
cmake --preset release && cmake --build --preset release
```

```bash
scripts/demo.sh
```

> 截圖清單的執行畫面已放在對應段落下方。

設計理念見 [ARCHITECTURE.md](ARCHITECTURE.md) 的第 5、6、7、9 節。

## 截圖清單

模組代號對應 [README](../README.md) 的「團隊分工」。「示範腳本」指 `scripts/demo.sh` 輸出中的段落編號；其餘指令使用預設的 port 9000，需先啟動 server。

| # | 模組 | 要證明的事 | 做法 |
| ---: | --- | --- | --- |
| 1 | B | Server 與 client 連結同一個動態函式庫 | `ldd build/release/bin/bank-server build/release/bin/bank-client`，找到 `libbank_common.so` |
| 2 | D | 100 條並行連線的延遲、吞吐量與一致性 | `build/release/bin/bank-benchmark --clients 100`，或 `scripts/dashboard.py` 的最後畫面 |
| 3 | C | 多個 process 同時交易，總額不變 | `ctest --preset release -R ConcurrentProcesses -V` |
| 4 | B | 1 個 master process 與 4 個 worker process | 示範腳本第 1 段 |
| 5 | B | 執行中使用 shared memory，關閉後沒有殘留 | 執行中：`grep bank_system /proc/<master PID>/maps`；關閉後：示範腳本第 6 段 |
| 6 | A | 損毀的封包會被 CRC32 擋下 | `ctest --preset release -R "BitFlip\|CorruptFrame"` |
| 7 | C | 連上後不登入，5 秒後被斷線 | `nc 127.0.0.1 9000`，server 日誌出現 `login timeout` |
| 8 | B | 轉帳途中 worker process 被 `kill -9`，復原後金額正確 | 示範腳本第 4 段 |
| 9 | A | 封包的 payload 不是明文 | `sudo tcpdump -i lo -X port 9000`，同時執行 `bank-client balance`：登入封包中找不到 PIN `1234`。對照組：server 與 client 都加上 `--xor-key 0`，就會看到 `1234` |

第 5 項不能用 `ls /dev/shm` 觀察：shared memory 建立後立刻 `shm_unlink`，名稱不會留在目錄中，因此 server 就算被 `kill -9` 也不會殘留。

## 共用函式庫：Server 與 client 連結同一個動態函式庫

```bash
ldd build/release/bin/bank-server build/release/bin/bank-client
```

![Server 與 client 都連結 libbank_common.so](images/evidence-01-shared-library.png)

## 啟動：1 個 master process 與 4 個 worker process

`PPID` 顯示 4 個 worker process 都是 master process 的 child process。

```text
[2026-12-17 05:20:35.618][71601][INFO ][storage.cc:92] created new ledger with 200 accounts
[2026-12-17 05:20:35.618][71601][INFO ][storage.cc:56] replayed 0 transactions from WAL, last txid 0
[2026-12-17 05:20:35.618][71601][INFO ][master.cc:99] listening on 127.0.0.1:19200 with 4 workers
    PID    PPID STAT COMMAND
  71601   71597 S<   build/release/bin/bank-server --data-dir /tmp/…
  71603   71601 S<   build/release/bin/bank-server --data-dir /tmp/…
  71604   71601 S<   build/release/bin/bank-server --data-dir /tmp/…
  71605   71601 S<   build/release/bin/bank-server --data-dir /tmp/…
  71606   71601 S<   build/release/bin/bank-server --data-dir /tmp/…
```

![1 個 master process 與 4 個 worker process](images/evidence-04-processes.png)

## 登入驗證：PIN 錯誤會被拒絕

帳戶不存在時也會得到相同的錯誤，不會洩漏哪些帳戶存在。

```text
$ bank-client --pin 0000 balance
error: AUTH_FAILED: wrong account or PIN
```

## 基本操作

```text
$ bank-client deposit 500 payroll
OK txid=1 balance=100500
$ bank-client withdraw 200
OK txid=2 balance=100300
```

## 並行交易：多個 process 同時交易，總額不變

```bash
ctest --preset release -R ConcurrentProcesses -V
```

![多個 process 同時交易的總額不變](images/evidence-03-concurrent-processes.png)

## 當機復原：轉帳扣款後、入帳前，worker 被 kill -9

Worker process 在扣款後、入帳前死亡。Master process 從 WAL 重建狀態，client 自動重送；兩個帳戶都只有一筆 txid 3 的轉帳，金額沒有遺失也沒有重複。

```text
$ bank-client transfer 2 700
[2026-12-17 05:20:35.675][71603][WARN ][failpoint.cc:30] failpoint reached, killing this process
[2026-12-17 05:20:35.675][71601][WARN ][master.cc:173] worker pid=71603 killed by signal 9
[2026-12-17 05:20:35.675][71601][WARN ][master.cc:139] starting fail-stop recovery
[2026-12-17 05:20:35.677][71601][INFO ][storage.cc:56] replayed 3 transactions from WAL, last txid 3
[2026-12-17 05:20:35.678][71601][INFO ][master.cc:147] recovery complete, 4 workers running
OK txid=3 balance=99600
(client reconnected and resent automatically; audit confirms transfer ran once)
$ bank-client audit
TXID     TIME                TYPE      SOURCE    COUNTERPARTY        DELTA      BALANCE
3        2026-12-17 05:20:35 transfer  -                    2         -700        99600
2        2026-12-17 05:20:35 withdraw  -                    -         -200       100300
1        2026-12-17 05:20:35 deposit   payroll              -         +500       100500
$ bank-client --account 2 audit
TXID     TIME                TYPE      SOURCE    COUNTERPARTY        DELTA      BALANCE
3        2026-12-17 05:20:35 transfer  internal             1         +700       100700
```

![轉帳途中 worker 被 kill -9，復原後金額正確](images/evidence-08-crash-recovery.png)

## 心跳：閒置逾時為 3 秒，閒置 7 秒後連線仍可使用

閒置時間超過上限，但互動模式會自動送出心跳，所以連線沒有中斷。

```text
Connected. Type 'help' for commands, 'quit' to leave.
bank> balance=99600
bank> balance=99600
bank>
```

## 執行中使用 shared memory

執行中可在 master process 的記憶體映射看到 shared memory：

```bash
grep bank_system /proc/<master PID>/maps
```

![執行中使用 shared memory](images/evidence-05-shared-memory.png)

## Graceful shutdown：SIGINT

所有 worker process 正常結束，沒有 zombie process，也沒有殘留的 shared memory。

```text
[2026-12-17 05:20:42.712][71601][INFO ][master.cc:56] received SIGINT, shutting down
[2026-12-17 05:20:42.713][71601][INFO ][master.cc:236] served 24 requests on 9 connections: 2 transactions, 1 duplicates
[2026-12-17 05:20:42.713][71601][INFO ][master.cc:242]   worker 0 handled 6 requests
[2026-12-17 05:20:42.713][71601][INFO ][master.cc:242]   worker 1 handled 13 requests
[2026-12-17 05:20:42.713][71601][INFO ][master.cc:242]   worker 2 handled 0 requests
[2026-12-17 05:20:42.713][71601][INFO ][master.cc:242]   worker 3 handled 5 requests
[2026-12-17 05:20:42.713][71601][INFO ][master.cc:227] shutdown complete
server exit code: 0
remaining processes: 0
remaining shared memory: 0
```

![Graceful shutdown 後沒有殘留的 process 或 shared memory](images/evidence-05-shared-memory-after.png)

## 重新啟動：資料仍然存在

重新啟動後從 snapshot 還原，餘額與 txid 都正確。

```text
[2026-12-17 05:20:42.728][71627][INFO ][storage.cc:56] replayed 0 transactions from WAL, last txid 3
[2026-12-17 05:20:42.729][71627][INFO ][master.cc:99] listening on 127.0.0.1:19200 with 4 workers
$ bank-client balance
balance=99600
```

## 100 條並行連線

```bash
build/release/bin/bank-benchmark --clients 100
```

![100 條並行連線的延遲、吞吐量與一致性](images/evidence-02-benchmark.png)

## 高負載下的當機復原

100 條連線持續送出請求時，每 5 秒 `kill -9` 一個 worker process，沒有任何請求失敗，餘額總和也正確。數據說明見 [BENCHMARK.md](BENCHMARK.md#結果壓測途中-kill--9)。

```bash
scripts/dashboard.py
```

![壓測途中 kill -9 的吞吐量與最慢請求](images/recovery.png)

## 完整性檢查：CRC32

終端機不容易直接展示封包損毀，因此以測試證明：`FrameTest.DetectsEverySingleBitFlip` 逐一翻轉 frame 中的每一個 bit，確認全部都會被拒絕；`ProtocolTest.CorruptFrameGetsErrorThenClose` 確認真正的 server 會回報 `INVALID_FRAME` 並關閉連線。

```bash
ctest --preset release -R "BitFlip|CorruptFrame"
```

![損毀的封包會被 CRC32 擋下](images/evidence-06-crc32.png)

## 封包的 payload 不是明文

預設 XOR key 90 時，登入封包中找不到 PIN `1234`；對照組在 server 與 client 都加上 `--xor-key 0` 後，可以看到明文 `1234`。

```bash
sudo tcpdump -i lo -X 'tcp port 9000 and tcp[tcpflags] & tcp-push != 0 and dst port 9000' -c 1
bank-client balance
```

![封包的 payload 不是明文](images/evidence-09-payload-obfuscation.png)

## 逾時處理

### 連線後不登入，5 秒後被斷線

```bash
nc 127.0.0.1 9000
```

![連線後不登入，server 日誌出現 login timeout](images/evidence-07-login-timeout.png)

```bash
ctest --preset release -R "NeverLogsIn|IncompleteFrame|NeverReads|IdleTimeout"
```

| 測試 | 情境 |
| --- | --- |
| `ClosesConnectionThatNeverLogsIn` | 連上後不登入 |
| `ClosesConnectionWithIncompleteFrame` | 只送出半個 frame |
| `ClosesClientThatNeverReads` | 只送請求、不收回應 |
| `ClosesAfterIdleTimeout` | 閒置過久 |
