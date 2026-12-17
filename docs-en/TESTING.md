# Testing

## Running

```bash
# All tests
ctest --preset debug

# Run only one category: unit, integration, stress
ctest --preset debug -L unit

# Run only tests whose names match
ctest --preset debug -R Failpoint
```

After modifying `libs/ledger` or `apps/server`, also run with sanitizers:

```bash
cmake --preset asan && cmake --build --preset asan && ctest --preset asan
cmake --preset tsan && cmake --build --preset tsan && ctest --preset tsan
```

TSan can only detect data races within the same process, so it mainly checks the client and benchmark program; synchronization between worker processes is verified by `ConcurrentProcessesPreserveTotal` and stress tests.

## Test Categories

| Label | Location | Approach |
| --- | --- | --- |
| unit | `tests/unit/` | Call each library directly without starting a server |
| integration | `tests/integration/` | Start a real `bank-server` and operate over TCP |
| stress | `tests/integration/stress_test.cc` | `bank-benchmark` with 100 concurrent connections |

## Acceptance Criteria Mapping

| SPEC Acceptance Criteria | Test |
| --- | --- |
| 100 concurrent clients, transactions maintain invariants | `StressTest.HundredConcurrentClients` |
| Data correct and no double debit after `kill -9` at the four stages | `FailpointTest.TransferHappensExactlyOnce` (4 variants) |
| Worker process dies during stress testing | `StressTest.HundredClientsSurviveWorkerCrashes` |
| Acknowledged transactions are not lost | `CrashRecoveryTest.AcknowledgedTransactionsSurviveMasterCrash` |
| SIGINT/SIGTERM graceful shutdown | `ShutdownTest.StopsCleanlyUnderLoad` (2 variants) |
| Resending does not execute twice | `ProtocolTest.ResentRequestOnNewConnectionIsNotExecutedTwice` |
| Heartbeat keeps connection alive, automatic reconnection | `LifecycleTest.HeartbeatKeepsIdleConnectionOpen` |
| Timeouts and abnormal clients | `ProtocolTest.Closes*`, `ConnectionTest.*` |
| Corrupted packets | `FrameTest.DetectsEverySingleBitFlip` |
| Corrupted WAL and snapshot | `StorageTest.*` |

## Not Covered

- **True power loss**: `kill -9` only simulates process death; the operating system's page cache still exists. Correctness after power loss relies on the guarantees of `fdatasync` and is not actually tested.
- **Disk errors**: handling of `write` and `fdatasync` failures has no automated tests.
