// 帳本、協定與 client 共用的業務型別。
#ifndef BANK_COMMON_TYPES_H_
#define BANK_COMMON_TYPES_H_

#include <cstdint>
#include <string>

#include "common/bytes.h"
#include "common/result.h"

namespace bank {

using AccountId = std::uint32_t;
// 金額一律使用整數最小貨幣單位，不使用浮點數，避免捨入誤差。
using Money = std::int64_t;

constexpr AccountId kNoAccount = 0;

// 數值會寫入 WAL、snapshot 與封包，不可更動。
enum class TransactionType : std::uint8_t {
  kDeposit = 1,
  kWithdraw = 2,
  kTransfer = 3,
};

// 資金來源，供稽核使用。
enum class FundSource : std::uint8_t {
  kNone = 0,              // 支出，沒有資金來源
  kCash = 1,              // 現金
  kPayroll = 2,           // 薪資
  kExternalBank = 3,      // 他行匯入
  kInternalTransfer = 4,  // 行內轉帳，來源帳戶記錄於 counterparty
};

const char* TransactionTypeName(TransactionType type);
const char* FundSourceName(FundSource source);
// 只接受儲值可用的來源：cash、payroll、external。
Result<FundSource> ParseDepositSource(const std::string& name);
bool IsDepositSource(FundSource source);

// 單一帳戶的一筆異動紀錄，稽核查詢的回傳單位。
struct HistoryEntry {
  std::uint64_t txid;
  std::int64_t timestamp_ms;  // Unix epoch 毫秒
  Money delta;                // 正數為收入，負數為支出
  Money balance_after;
  AccountId counterparty;  // 轉帳的對方帳戶，其他交易為 kNoAccount
  TransactionType type;
  FundSource source;
};

void WriteHistoryEntry(const HistoryEntry& entry, ByteWriter* writer);
HistoryEntry ReadHistoryEntry(ByteReader* reader);

}  // namespace bank

#endif  // BANK_COMMON_TYPES_H_
