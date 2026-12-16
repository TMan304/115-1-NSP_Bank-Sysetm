// Write-ahead log：交易套用到 shared memory 之前，先寫入這裡並持久化。
// Record 為固定長度，格式見 docs/ARCHITECTURE.md。
#ifndef BANK_LEDGER_WAL_H_
#define BANK_LEDGER_WAL_H_

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "common/bytes.h"
#include "common/result.h"
#include "common/unique_fd.h"
#include "ledger/ledger.h"

namespace bank::ledger {

constexpr std::size_t kWalRecordBytes = 64;

Bytes EncodeWalRecord(const Transaction& transaction);
// 長度、magic、CRC 或 type 不正確時回傳錯誤。
Result<Transaction> DecodeWalRecord(const std::uint8_t* data, std::size_t size);

class Wal {
 public:
  // 開啟 <directory>/wal.log，不存在時建立。
  static Result<Wal> Open(const std::string& directory);

  // 讀出所有完整的 record。寫到一半就中斷的最後一筆（torn tail）會被忽略；
  // 若損毀發生在檔案中間則回傳錯誤，因為後面可能還有已經回覆 client 的交易。
  Result<std::vector<Transaction>> ReadAll() const;

  // 在 offset 寫入一筆 record。offset 由 shared memory 統一管理，
  // 因為所有 worker process 共用同一個檔案。成功後仍需呼叫 Sync()。
  Status Write(const Transaction& transaction, std::uint64_t offset) const;
  Status Sync() const;

  // 清空檔案，只能在 snapshot 已持久化之後呼叫。
  Status Truncate() const;

 private:
  explicit Wal(UniqueFd fd) : fd_(std::move(fd)) {}

  UniqueFd fd_;
};

}  // namespace bank::ledger

#endif  // BANK_LEDGER_WAL_H_
