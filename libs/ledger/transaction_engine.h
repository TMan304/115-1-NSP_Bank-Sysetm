// TransactionEngine：worker process 執行交易與查詢的唯一入口。
// 負責 lock、idempotency、WAL 與 shared memory 之間的順序，確保 ACID。
#ifndef BANK_LEDGER_TRANSACTION_ENGINE_H_
#define BANK_LEDGER_TRANSACTION_ENGINE_H_

#include <cstddef>
#include <cstdint>
#include <vector>

#include "common/result.h"
#include "common/types.h"
#include "ledger/ledger.h"
#include "ledger/shared_region.h"
#include "ledger/storage.h"

namespace bank::ledger {

struct TransactionResult {
  std::uint64_t txid;
  Money balance;
};

class TransactionEngine {
 public:
  // 每累積 snapshot_interval 筆交易就做一次 checkpoint。
  // data 與 storage 必須活得比 engine 久。
  TransactionEngine(SharedData* data, const Storage* storage,
                    std::uint64_t snapshot_interval)
      : data_(data), storage_(storage), snapshot_interval_(snapshot_interval) {}

  // 執行交易；transaction 的 txid 與 timestamp_ms 由 engine 填入。
  // 回傳成功時，交易必定已經持久化。重送的請求會得到與第一次相同的結果。
  Result<TransactionResult> Execute(Transaction transaction);

  Result<Money> Balance(AccountId account);
  Result<std::vector<HistoryEntry>> History(AccountId account,
                                            std::size_t limit);

 private:
  void CheckpointIfNeeded();

  SharedData* data_;
  const Storage* storage_;
  std::uint64_t snapshot_interval_;
};

}  // namespace bank::ledger

#endif  // BANK_LEDGER_TRANSACTION_ENGINE_H_
