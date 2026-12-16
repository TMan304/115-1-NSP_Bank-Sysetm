# 測試

## 執行

```bash
# 全部測試
ctest --preset debug

# 只跑其中一類：unit、integration、stress
ctest --preset debug -L unit

# 只跑名稱符合的測試
ctest --preset debug -R Failpoint
```

修改 `libs/ledger` 或 `apps/server` 後，請同時以 sanitizer 執行：

```bash
cmake --preset asan && cmake --build --preset asan && ctest --preset asan
cmake --preset tsan && cmake --build --preset tsan && ctest --preset tsan
```

TSan 只能偵測同一個 process 內的 data race，因此主要檢查 client 與壓測程式；worker process 之間的同步由 `ConcurrentProcessesPreserveTotal` 與壓力測試驗證。

## 測試種類

| 標籤 | 位置 | 作法 |
| --- | --- | --- |
| unit | `tests/unit/` | 直接呼叫各 library，不啟動 server |
| integration | `tests/integration/` | 啟動真正的 `bank-server`，經由 TCP 操作 |
| stress | `tests/integration/stress_test.cc` | 100 條並行連線的 `bank-benchmark` |

## 驗收條件對照

| SPEC 驗收條件 | 測試 |
| --- | --- |
| 100 個並行 client，交易維持不變量 | `StressTest.HundredConcurrentClients` |
| 四個階段 `kill -9` 後資料正確、不重複扣款 | `FailpointTest.TransferHappensExactlyOnce`（4 種） |
| 壓測途中 worker process 死亡 | `StressTest.HundredClientsSurviveWorkerCrashes` |
| 已回覆的交易不會遺失 | `CrashRecoveryTest.AcknowledgedTransactionsSurviveMasterCrash` |
| SIGINT/SIGTERM 優雅關閉 | `ShutdownTest.StopsCleanlyUnderLoad`（2 種） |
| 重送不重複執行 | `ProtocolTest.ResentRequestOnNewConnectionIsNotExecutedTwice` |
| 心跳維持連線、自動重連 | `LifecycleTest.HeartbeatKeepsIdleConnectionOpen` |
| 逾時與異常 client | `ProtocolTest.Closes*`、`ConnectionTest.*` |
| 封包損毀 | `FrameTest.DetectsEverySingleBitFlip` |
| WAL 與 snapshot 損毀 | `StorageTest.*` |

## 沒有涵蓋的範圍

- **真正的斷電**：`kill -9` 只模擬 process 死亡，作業系統的 page cache 仍然存在。斷電後的正確性依靠 `fdatasync` 的保證，沒有實際測試。
- **磁碟錯誤**：`write` 與 `fdatasync` 失敗的處理沒有自動化測試。
