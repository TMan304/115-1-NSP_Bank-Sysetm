#include "ledger/transaction_engine.h"

#include <chrono>

#include "common/log.h"
#include "ledger/failpoint.h"

namespace bank::ledger {
namespace {

std::int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::system_clock::now().time_since_epoch())
      .count();
}

Error Rejected(ErrorCode code) {
  return Error{code, "request rejected, ledger unchanged"};
}

}  // namespace

Result<TransactionResult> TransactionEngine::Execute(Transaction transaction) {
  // 整個流程都持有同一個 mutex，所有交易依序執行，因此是 serializable。
  const LedgerLock lock(data_);
  LedgerState* ledger = &data_->ledger;

  // 1. Idempotency：重送的請求直接回傳先前的結果。
  const RequestLookup lookup = LookupRequest(*ledger, transaction);
  switch (lookup.kind) {
    case RequestKind::kNew: break;
    case RequestKind::kDuplicate:
      data_->metrics.duplicate_requests.fetch_add(1);
      return TransactionResult{lookup.previous->transaction.txid,
                               lookup.previous->balance_after};
    case RequestKind::kStale: return Rejected(ErrorCode::kStaleRequest);
    case RequestKind::kConflict: return Rejected(ErrorCode::kRequestConflict);
  }

  // 2. Consistency：被拒絕的交易不寫 WAL，也不改變任何狀態。
  const ErrorCode code = ValidateTransaction(*ledger, transaction);
  if (code != ErrorCode::kOk) return Rejected(code);

  // 3. Durability：WAL 必須先持久化，之後的步驟才能讓交易生效。
  transaction.txid = ledger->last_txid + 1;
  transaction.timestamp_ms = NowMs();
  HitFailpoint(Failpoint::kBeforeWal);
  if (Status written = storage_->wal().Write(transaction, data_->wal_bytes);
      !written.ok()) {
    // wal_bytes 沒有前進，下一筆交易會覆蓋這筆不完整的 record。
    BANK_LOG_ERROR("transaction aborted: %s", written.error().message.c_str());
    return Error{ErrorCode::kStorageFailure, "cannot write WAL"};
  }
  if (Status synced = storage_->wal().Sync(); !synced.ok()) {
    // fdatasync 失敗後無法得知資料是否已落到磁碟，不能回覆成功或失敗，
    // 只能由 recovery 重新讀取檔案來決定。
    FailStop(synced.error().message);
  }
  HitFailpoint(Failpoint::kAfterFsync);

  // 4. Atomicity：從這裡開始交易必定生效。中途死亡則由 recovery 重放 WAL。
  const Money balance = ApplyTransaction(transaction, ledger);
  data_->wal_bytes += kWalRecordBytes;
  ++data_->records_since_snapshot;
  data_->metrics.transactions_committed.fetch_add(1);

  CheckpointIfNeeded();
  return TransactionResult{transaction.txid, balance};
}

Result<Money> TransactionEngine::Balance(AccountId account) {
  const LedgerLock lock(data_);
  const Account* found = FindAccount(data_->ledger, account);
  if (found == nullptr) return Rejected(ErrorCode::kAccountNotFound);
  return found->balance;
}

Result<std::vector<HistoryEntry>> TransactionEngine::History(
    AccountId account, std::size_t limit) {
  const LedgerLock lock(data_);
  const Account* found = FindAccount(data_->ledger, account);
  if (found == nullptr) return Rejected(ErrorCode::kAccountNotFound);
  return RecentHistory(*found, limit);
}

void TransactionEngine::CheckpointIfNeeded() {
  if (data_->records_since_snapshot < snapshot_interval_) return;
  // 無論成功與否都重新計數，避免磁碟有問題時每筆交易都重試一次。
  data_->records_since_snapshot = 0;
  if (Status saved = storage_->SaveState(data_->ledger); !saved.ok()) {
    // 交易本身已在 WAL 中，所以不受影響；wal_bytes 不變，繼續往後寫。
    BANK_LOG_ERROR("snapshot failed: %s", saved.error().message.c_str());
    return;
  }
  if (Status truncated = storage_->wal().Truncate(); !truncated.ok()) {
    // 無法確定檔案目前的長度，繼續寫入可能在中間留下空洞。
    FailStop(truncated.error().message);
  }
  data_->wal_bytes = 0;
}

}  // namespace bank::ledger
