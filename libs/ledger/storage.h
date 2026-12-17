// Storage：管理資料目錄，負責 recovery 與 checkpoint。
#ifndef BANK_LEDGER_STORAGE_H_
#define BANK_LEDGER_STORAGE_H_

#include <cstdint>
#include <string>

#include "common/result.h"
#include "common/unique_fd.h"
#include "ledger/ledger.h"
#include "ledger/wal.h"

namespace bank::ledger {

class Storage {
 public:
  // 建立並鎖住資料目錄，確保同一份資料同時只有一個 server 使用。
  // Lock 由 fork 出來的 worker process 共同持有，全部結束後才會釋放。
  static Result<Storage> Open(const std::string& directory);

  // 從 snapshot + WAL 還原 state，驗證不變量後寫入新的 snapshot 並清空 WAL。
  // 第一次啟動（沒有任何資料）時改為建立新帳本。state 必須已清零。
  Status Recover(std::uint32_t account_count, Money initial_balance,
                 LedgerState* state) const;

  // 把 state 寫成 snapshot，不動 WAL。呼叫時不可有其他 process 修改 state。
  Status SaveState(const LedgerState& state) const;

  // SaveState 成功後再清空 WAL。
  Status Checkpoint(const LedgerState& state) const;

  const Wal& wal() const { return wal_; }

 private:
  Storage(std::string directory, UniqueFd lock, Wal wal)
      : directory_(std::move(directory)),
        lock_(std::move(lock)),
        wal_(std::move(wal)) {}

  std::string directory_;
  UniqueFd lock_;
  Wal wal_;
};

}  // namespace bank::ledger

#endif  // BANK_LEDGER_STORAGE_H_
