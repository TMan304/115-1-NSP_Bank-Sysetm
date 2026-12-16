// 帳本的狀態與規則。這裡只有記憶體中的純邏輯，不做 I/O 也不處理 lock：
//   - 平常由 TransactionEngine 在持有 lock 時呼叫
//   - recovery 時由 Storage 重放 WAL 呼叫
// 兩條路徑共用 ApplyTransaction，因此重放結果必然與當時執行的結果相同。
#ifndef BANK_LEDGER_LEDGER_H_
#define BANK_LEDGER_LEDGER_H_

#include <cstddef>
#include <cstdint>
#include <vector>

#include "common/error.h"
#include "common/result.h"
#include "common/types.h"

namespace bank::ledger {

constexpr std::uint32_t kMaxAccounts = 4096;
constexpr std::size_t kHistoryPerAccount = 32;
// 最大餘額 x 最大帳戶數仍在 int64 範圍內，因此加總時不會 overflow。
constexpr Money kMaxBalance = 1'000'000'000'000'000;

// 一筆交易。內容足以重放，也是 WAL record 的內容。
struct Transaction {
  std::uint64_t txid;
  std::int64_t timestamp_ms;
  std::uint64_t client_id;
  std::uint64_t request_id;
  Money amount;            // 一律為正數
  AccountId account;       // 發起交易的帳戶
  AccountId counterparty;  // 轉帳的收款帳戶，其他交易為 kNoAccount
  TransactionType type;
  FundSource source;
};

struct Account {
  Money balance;
  std::uint64_t history_count;  // 歷來異動總筆數
  // Ring buffer：第 n 筆異動存放在 history[n % kHistoryPerAccount]。
  HistoryEntry history[kHistoryPerAccount];
};

// 每個 client 最近一筆完成的交易，用來辨識重送的請求。
// transaction.txid 為 0 代表此 slot 未使用。
struct ClientSlot {
  Transaction transaction;
  Money balance_after;
};

// client_id 先決定 set，再於該 set 的 way 中尋找。set 滿了才淘汰最舊的 client，
// 因此查詢時間固定，記憶體用量也有上限。
constexpr std::size_t kClientSets = 1024;
constexpr std::size_t kClientWays = 16;

// 直接放在 shared memory 中，所以不可包含指標或會配置記憶體的型別。
struct LedgerState {
  std::uint64_t last_txid;
  Money expected_total;  // 所有帳戶餘額應有的總和
  std::uint32_t account_count;
  Account accounts[kMaxAccounts];  // 帳號 n 存放在 accounts[n - 1]
  ClientSlot clients[kClientSets][kClientWays];
};

// state 必須已清零。建立帳號 1..account_count，每個帳戶的餘額為 initial_balance。
void InitializeLedger(std::uint32_t account_count, Money initial_balance,
                      LedgerState* state);

// 找不到帳戶時回傳 nullptr。
const Account* FindAccount(const LedgerState& state, AccountId id);

// 檢查交易能否執行；可以時回傳 kOk。不修改 state。
ErrorCode ValidateTransaction(const LedgerState& state,
                              const Transaction& transaction);

// 執行交易並回傳發起帳戶的新餘額。transaction 必須已通過 ValidateTransaction。
Money ApplyTransaction(const Transaction& transaction, LedgerState* state);

// 請求與該 client 先前紀錄的關係。
enum class RequestKind {
  kNew,        // 沒看過，應該執行
  kDuplicate,  // 與最近一筆完全相同，應回傳先前的結果
  kStale,      // 比最近一筆更舊，結果已經不在了
  kConflict,   // request_id 相同但內容不同，是 client 的錯誤
};
struct RequestLookup {
  RequestKind kind;
  const ClientSlot* previous;  // 只有 kDuplicate 時有效
};
RequestLookup LookupRequest(const LedgerState& state,
                            const Transaction& transaction);

// 由新到舊取得最多 limit 筆異動。
std::vector<HistoryEntry> RecentHistory(const Account& account,
                                        std::size_t limit);

// 檢查沒有負餘額，且餘額總和等於 expected_total。
Status CheckInvariants(const LedgerState& state);

// 將 slot 放回 clients 表，載入 snapshot 時使用。
void StoreClientSlot(const ClientSlot& slot, LedgerState* state);

}  // namespace bank::ledger

#endif  // BANK_LEDGER_LEDGER_H_
